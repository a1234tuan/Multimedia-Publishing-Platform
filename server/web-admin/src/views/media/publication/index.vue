<template>
  <div class="app-container">
    <div class="mb16">
      <h2>通知管理</h2>
      <p>保存草稿后，点击发布让展示端同步。撤销发布会把通知退回草稿。</p>
      <el-button v-hasPermi="['media:publication:add']" type="primary" icon="Plus" @click="openEditor()">
        新建通知
      </el-button>
      <el-button icon="Refresh" :loading="loading" @click="load">刷新列表</el-button>
    </div>

    <el-table v-loading="loading" :data="rows" row-key="id" empty-text="还没有通知">
      <el-table-column label="标题" prop="title" min-width="180" show-overflow-tooltip />
      <el-table-column label="类型" width="86">
        <template #default="{ row }">{{ typeLabels[row.type] }}</template>
      </el-table-column>
      <el-table-column label="正文或媒体说明" prop="content" min-width="200" show-overflow-tooltip />
      <el-table-column label="发布范围" width="160" show-overflow-tooltip>
        <template #default="{ row }">
          <el-tag v-if="row.targetTerminalId" type="warning" effect="light">
            定向：{{ row.targetTerminalName || row.targetTerminalId }}
          </el-tag>
          <el-tag v-else type="primary" effect="plain">全部终端</el-tag>
        </template>
      </el-table-column>
      <el-table-column label="状态" width="100">
        <template #default="{ row }">
          <el-tag :type="row.status === 'published' ? 'success' : 'info'">
            {{ row.status === 'published' ? '已发布' : '草稿' }}
          </el-tag>
        </template>
      </el-table-column>
      <el-table-column label="操作" width="200">
        <template #default="{ row }">
          <el-button v-hasPermi="['media:publication:edit']" link type="primary" @click="openEditor(row)">
            编辑
          </el-button>
          <el-button
            v-if="row.status === 'draft'"
            v-hasPermi="['media:publication:publish']"
            link
            type="primary"
            :disabled="changing"
            @click="changeState(row, publishNotice, '已发布')"
          >
            发布
          </el-button>
          <el-button
            v-else
            v-hasPermi="['media:publication:withdraw']"
            link
            type="danger"
            :disabled="changing"
            @click="changeState(row, withdrawNotice, '已撤销发布')"
          >
            撤销发布
          </el-button>
        </template>
      </el-table-column>
    </el-table>
    <pagination
      v-show="total > 0"
      v-model:page="query.pageNum"
      v-model:limit="query.pageSize"
      :total="total"
      @pagination="load"
    />

    <el-dialog
      v-model="editorOpen"
      :title="form.id ? '编辑通知' : '新建通知'"
      width="min(540px, 92vw)"
      :close-on-click-modal="false"
      :close-on-press-escape="!saving"
      :show-close="!saving"
      @opened="titleInput?.focus()"
      @closed="clearMedia"
    >
      <el-form ref="editorForm" :model="form" :rules="rules" :disabled="saving" label-position="top">
        <el-form-item v-if="!form.id" label="通知类型">
          <el-radio-group v-model="form.type" @change="clearMedia">
            <el-radio value="text">文字</el-radio>
            <el-radio v-hasPermi="['media:publication:upload']" value="image">图片</el-radio>
            <el-radio v-hasPermi="['media:publication:upload']" value="video">视频</el-radio>
            <el-radio value="live">直播</el-radio>
          </el-radio-group>
        </el-form-item>
        <el-form-item label="通知标题" prop="title">
          <el-input ref="titleInput" v-model="form.title" maxlength="120" />
        </el-form-item>
        <el-form-item label="发布范围">
          <el-select v-model="form.targetTerminalId" placeholder="全部终端（广播）" style="width: 100%">
            <el-option label="全部终端（广播）" value="" />
            <el-option
              v-for="item in terminals"
              :key="item.terminalId"
              :label="`${item.terminalName}（${item.online ? '在线' : '离线'} · ${item.terminalId}）`"
              :value="item.terminalId"
            />
          </el-select>
        </el-form-item>
        <el-form-item v-if="form.type === 'live'" label="直播源">
          <span>手机摄像头 · QtCam</span>
          <p class="media-hint">在 Larix 开始推流。发布后目标终端自动切入直播，撤销后停止播放。手机停推时终端会等待重连。</p>
        </el-form-item>
        <el-form-item :label="form.type === 'text' ? '通知正文' : typeLabels[form.type] + '说明（可选）'" prop="content">
          <el-input v-model="form.content" type="textarea" :rows="5" maxlength="10000" />
        </el-form-item>
        <el-form-item v-if="uploadRule && !form.id" :label="typeLabels[form.type] + '文件'" for="publication-media" required>
          <input
            :key="form.type"
            id="publication-media"
            type="file"
            :accept="uploadRule.accept"
            aria-describedby="publication-media-hint"
            :disabled="saving"
            @change="chooseMedia"
          />
          <p id="publication-media-hint" class="media-hint">
            {{ uploadRule.hint }}，最大 {{ uploadRule.maxMiB }} MiB。
          </p>
          <template v-if="previewUrl">
            <img v-if="form.type === 'image'" :src="previewUrl" class="media-preview" alt="选中的图片预览" />
            <video v-else :src="previewUrl" class="media-preview" controls preload="metadata" aria-label="选中的视频预览" />
          </template>
        </el-form-item>
      </el-form>
      <template #footer>
        <el-button :disabled="saving" @click="editorOpen = false">取消</el-button>
        <el-button type="primary" :loading="saving" @click="save">
          {{ form.id ? '保存修改' : '保存草稿' }}
        </el-button>
      </template>
    </el-dialog>
  </div>
</template>

<script setup name="MediaPublication">
import { computed, nextTick, onBeforeUnmount, reactive, ref } from 'vue'
import { ElMessage } from 'element-plus'
import { editMedia, editText, listPublications, publishNotice, saveDraft, saveLiveDraft, saveMediaDraft, withdrawNotice } from '@/api/media/publication'
import { listTerminals } from '@/api/media/terminal'

const query = reactive({ pageNum: 1, pageSize: 10 })
const rows = ref([])
const total = ref(0)
const terminals = ref([])
const loading = ref(false)
const changing = ref(false)
const editorOpen = ref(false)
const saving = ref(false)
const form = ref({})
const editorForm = ref()
const titleInput = ref()
const mediaFile = ref()
const previewUrl = ref('')
const typeLabels = { text: '文字', image: '图片', video: '视频', live: '直播' }
const bytesPerMiB = 1024 * 1024
const mediaRules = {
  image: { accept: '.png,.jpg,.jpeg', extension: /\.(png|jpe?g)$/i, maxMiB: 8, hint: '选择一张 PNG 或 JPEG' },
  video: { accept: '.mp4', extension: /\.mp4$/i, maxMiB: 100, hint: '选择一个 MP4，推荐 H.264' }
}
const uploadRule = computed(() => mediaRules[form.value.type])
const rules = {
  title: [{ required: true, whitespace: true, message: '请输入通知标题', trigger: 'blur' }],
  content: [{
    validator: (_rule, value, done) => {
      if (form.value.type === 'text' && !value?.trim()) return done(new Error('请输入通知正文'))
      done()
    },
    trigger: 'blur'
  }]
}
let lastListRequest = 0

async function load() {
  const requestId = ++lastListRequest
  loading.value = true
  try {
    const result = await listPublications({ ...query })
    if (requestId === lastListRequest) {
      rows.value = result.rows
      total.value = result.total
    }
  } catch {
    // 若依请求层已经提示错误。
  } finally {
    if (requestId === lastListRequest) {
      loading.value = false
    }
  }
}

async function loadTerminals() {
  try {
    const res = await listTerminals()
    terminals.value = res?.data?.terminals ?? []
  } catch {
    terminals.value = []
  }
}

function openEditor(row) {
  clearMedia()
  loadTerminals()
  form.value = row
    ? {
        id: row.id,
        expectedVersion: row.version,
        title: row.title,
        content: row.content,
        type: row.type,
        targetTerminalId: row.targetTerminalId || ''
      }
    : { title: '', content: '', type: 'text', targetTerminalId: '' }
  editorOpen.value = true
  nextTick(() => editorForm.value?.clearValidate())
}

function clearMedia() {
  if (previewUrl.value) URL.revokeObjectURL(previewUrl.value)
  previewUrl.value = ''
  mediaFile.value = undefined
}

function chooseMedia(event) {
  const file = event.target.files[0]
  clearMedia()
  if (!file) return
  const rule = uploadRule.value
  if (file.size > rule.maxMiB * bytesPerMiB) {
    event.target.value = ''
    const size = (file.size / bytesPerMiB).toFixed(2)
    ElMessage.error(`所选文件为 ${size} MiB，超过 ${rule.maxMiB} MiB 上限`)
    return
  }
  if (!rule.extension.test(file.name) || file.size === 0) {
    event.target.value = ''
    ElMessage.error(file.size === 0 ? '所选文件为空' : rule.hint)
    return
  }
  mediaFile.value = file
  previewUrl.value = URL.createObjectURL(file)
}

async function save() {
  if (saving.value) return
  saving.value = true
  try {
    const valid = await editorForm.value.validate().catch(() => false)
    if (!valid) return

    const { id, expectedVersion, title, content, type, targetTerminalId } = form.value
    const normalizedTarget = targetTerminalId || null
    if (id) {
      const data = { title, content, expectedVersion, targetTerminalId: normalizedTarget }
      if (type === 'text') await editText(id, data)
      else await editMedia(type, id, data)
      ElMessage.success('已保存修改')
    } else {
      if (uploadRule.value) {
        if (!mediaFile.value) {
          ElMessage.warning('请先选择' + typeLabels[type] + '文件')
          return
        }
        await saveMediaDraft(type, title, content, mediaFile.value, normalizedTarget)
      } else {
        const create = type === 'live' ? saveLiveDraft : saveDraft
        await create({ title, content, targetTerminalId: normalizedTarget })
      }
      query.pageNum = 1
      ElMessage.success('已保存为草稿')
    }
    editorOpen.value = false
    await load()
  } catch {
    await load()
  } finally {
    saving.value = false
  }
}

async function changeState(row, action, message) {
  if (changing.value) return
  changing.value = true
  try {
    await action(row.id, row.version)
    ElMessage.success(message)
  } catch {
    // 刷新列表，显示服务端当前状态。
  } finally {
    await load()
    changing.value = false
  }
}

load()
onBeforeUnmount(clearMedia)
</script>

<style scoped>
.media-hint {
  flex-basis: 100%;
  margin: 4px 0;
  color: var(--el-text-color-secondary);
}

.media-preview {
  display: block;
  max-width: 100%;
  max-height: 180px;
  object-fit: contain;
}
</style>
