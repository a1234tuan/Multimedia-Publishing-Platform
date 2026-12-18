<template>
  <div class="app-container">
    <div class="header-row mb16">
      <div>
        <h2>终端监控</h2>
        <p class="subtitle">
          Qt 展示终端每 5 秒上报一次心跳与当前展示内容；超过 {{ timeoutSeconds }} 秒无心跳或主动退出时标记为离线。
        </p>
      </div>
      <div class="header-actions">
        <el-switch v-model="autoRefresh" active-text="3秒自动刷新" />
        <el-button icon="Refresh" :loading="loading" @click="load">立即刷新</el-button>
      </div>
    </div>

    <el-row :gutter="16" class="mb16">
      <el-col :xs="24" :sm="8">
        <el-card shadow="never" class="stat-card">
          <div class="stat-label">已接入终端总数</div>
          <div class="stat-value">{{ summary.totalCount }}</div>
        </el-card>
      </el-col>
      <el-col :xs="24" :sm="8">
        <el-card shadow="never" class="stat-card stat-online">
          <div class="stat-label">在线终端</div>
          <div class="stat-value">{{ summary.onlineCount }}</div>
        </el-card>
      </el-col>
      <el-col :xs="24" :sm="8">
        <el-card shadow="never" class="stat-card stat-offline">
          <div class="stat-label">离线终端</div>
          <div class="stat-value">{{ summary.offlineCount }}</div>
        </el-card>
      </el-col>
    </el-row>

    <el-table v-loading="loading" :data="summary.terminals" row-key="terminalId" empty-text="暂未有 Qt 展示端接入，请启动并登录客户端">
      <el-table-column label="终端名称" prop="terminalName" min-width="160" show-overflow-tooltip />
      <el-table-column label="终端编号" prop="terminalId" min-width="160" show-overflow-tooltip />
      <el-table-column label="在线状态" width="120">
        <template #default="{ row }">
          <el-tag :type="row.online ? 'success' : 'danger'" effect="light">
            {{ row.statusText }}
          </el-tag>
        </template>
      </el-table-column>
      <el-table-column label="客户端 IP" prop="clientIp" width="140" />
      <el-table-column label="当前展示内容" min-width="200" show-overflow-tooltip>
        <template #default="{ row }">
          <span v-if="row.online && row.currentTitle">{{ row.currentTitle }}</span>
          <span v-else class="muted">{{ row.online ? '空闲（暂无已发布通知）' : '—' }}</span>
        </template>
      </el-table-column>
      <el-table-column label="最后心跳" width="180">
        <template #default="{ row }">
          <div>{{ formatTime(row.lastSeenAt) }}</div>
          <div class="muted small">{{ formatIdle(row.idleSeconds) }}</div>
        </template>
      </el-table-column>
    </el-table>
  </div>
</template>

<script setup name="MediaTerminal">
import { onBeforeUnmount, reactive, ref, watch } from 'vue'
import { listTerminals } from '@/api/media/terminal'

const loading = ref(false)
const autoRefresh = ref(true)
const timeoutSeconds = ref(15)
const summary = reactive({
  totalCount: 0,
  onlineCount: 0,
  offlineCount: 0,
  terminals: []
})

let timer = null
let requestSeq = 0

async function load() {
  const seq = ++requestSeq
  loading.value = true
  try {
    const res = await listTerminals()
    if (seq === requestSeq && res?.data) {
      summary.totalCount = res.data.totalCount ?? 0
      summary.onlineCount = res.data.onlineCount ?? 0
      summary.offlineCount = res.data.offlineCount ?? 0
      timeoutSeconds.value = res.data.timeoutSeconds ?? 15
      summary.terminals = res.data.terminals ?? []
    }
  } catch {
    // 若依请求层已处理错误提示。
  } finally {
    if (seq === requestSeq) {
      loading.value = false
    }
  }
}

function formatTime(iso) {
  if (!iso) return '—'
  const date = new Date(iso)
  if (Number.isNaN(date.getTime())) return iso
  return date.toLocaleString('zh-CN', { hour12: false })
}

function formatIdle(seconds) {
  if (seconds == null) return ''
  if (seconds < 60) return `${seconds} 秒前`
  const mins = Math.floor(seconds / 60)
  if (mins < 60) return `${mins} 分钟前`
  const hours = Math.floor(mins / 60)
  return `${hours} 小时前`
}

function syncTimer() {
  if (timer) {
    clearInterval(timer)
    timer = null
  }
  if (autoRefresh.value) {
    timer = setInterval(() => {
      if (!loading.value) load()
    }, 3000)
  }
}

watch(autoRefresh, syncTimer)
load()
syncTimer()

onBeforeUnmount(() => {
  if (timer) clearInterval(timer)
})
</script>

<style scoped>
.header-row {
  display: flex;
  flex-wrap: wrap;
  justify-content: space-between;
  align-items: flex-start;
  gap: 12px;
}

.header-actions {
  display: flex;
  align-items: center;
  gap: 12px;
}

.subtitle {
  margin: 4px 0 0;
  color: var(--el-text-color-secondary);
}

.stat-card {
  border-radius: 8px;
}

.stat-label {
  font-size: 13px;
  color: var(--el-text-color-secondary);
}

.stat-value {
  margin-top: 6px;
  font-size: 28px;
  font-weight: 700;
  color: #0f172a;
}

.stat-online .stat-value {
  color: #16a34a;
}

.stat-offline .stat-value {
  color: #dc2626;
}

.muted {
  color: var(--el-text-color-secondary);
}

.small {
  font-size: 12px;
}
</style>
