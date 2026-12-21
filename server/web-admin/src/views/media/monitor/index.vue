<template>
  <div ref="board" class="room" :class="{ alarm: sensor.active }">
    <header>
      <div class="brand"><el-icon><DataAnalysis /></el-icon></div>
      <div class="headline"><h1>机房环境与视频监控</h1><small>1 号机房　/　温度监测 · 视频联动</small></div>
      <span class="connection" :class="{ up: connected && !fault }"><b></b>{{ fault ? '数据中断' : connected ? 'MQTT 已连接' : 'MQTT 未连接' }}</span>
      <time>{{ stamp(sensor.now, true) }}</time>
      <button class="full" @click="toggleFull"><el-icon><FullScreen /></el-icon>{{ fullscreen ? '退出全屏' : '全屏' }}</button>
    </header>
    <div v-if="fault" class="error">无法刷新监控数据，当前显示上次结果。<button @click="refresh">重新连接</button></div>
    <div class="matrix">
      <section class="meter">
        <h2><i></i>实时温度<span class="badge" :class="{ hot: sensor.active }">{{ state }}</span></h2>
        <div class="dial">
          <svg viewBox="0 0 220 176" aria-hidden="true">
            <path d="M 36 154 A 91 91 0 1 1 184 154" fill="none" stroke="#1d3b50" stroke-width="11" stroke-linecap="round"/>
            <path d="M 36 154 A 91 91 0 1 1 184 154" fill="none" stroke="currentColor" stroke-width="11" stroke-linecap="round"
              pathLength="100" :stroke-dasharray="(temperature || 0) + ' 100'" :opacity="temperature != null ? 1 : 0"/>
            <path d="M 46 147 A 79 79 0 1 1 174 147" fill="none" stroke="#6996b1" stroke-width="5" stroke-dasharray="1 6"/>
            <path d="M 110 8 l -5 -7 h 10 Z" fill="#fb9964" />
          </svg>
          <div class="degree">{{ temperature == null ? '—' : temperature.toFixed(1) }}<sup>℃</sup></div>
          <span class="device">{{ sensor.deviceId || 'TEMP-001' }} · 模拟</span>
        </div>
        <div class="gates"><div>触发 <b>≥ {{ sensor.high }}℃</b></div><div>解除 <b>＜ {{ sensor.low }}℃</b></div></div>
      </section>
      <section class="chart">
        <h2><i></i>温度趋势 <span>{{ sensor.running ? '最近 2 分钟' : '上次模拟' }} · ℃</span></h2>
        <Trend :sensor="sensor" />
        <div class="legend"><span>上报值</span><span>告警线</span><span>恢复线</span><em>{{ !sensor.running ? '模拟已停止' : connected && sensor.fresh && !fault ? '每秒上报' : '等待上报' }}</em></div>
      </section>
      <section class="controls">
        <h2><i></i>温度模拟器<span>{{ canOperate ? 'TEMP-001' : '只读' }}</span></h2>
        <label class="field" for="destination">联动终端 <small>{{ sensor.running ? '停用后可更换' : '仅限单个终端' }}</small></label>
        <select id="destination" :disabled="!canOperate || busy || sensor.running" v-model="target">
          <option value="" disabled>请选择已登记的终端</option>
          <option v-for="t in choices" :key="t.id" :value="t.id">{{ t.name }} · {{ t.online ? '在线' : '离线' }}</option>
        </select>
        <label class="field" for="temp">设定温度 <strong>{{ Number(value).toFixed(1) }} ℃</strong></label>
        <input type="range" id="temp" min="0" max="100" step="0.5" v-model.number="value" :disabled="!canOperate || busy"
          @input="editing = true" @change="adjust(value)" @blur="editing = false" />
        <div class="presets">
          <button v-for="p in presets" :key="p.temp" :disabled="!canOperate || busy"
            :class="{ picked: value === p.temp, danger: p.temp >= 50 }" @click="adjust(p.temp)">{{ p.name }} {{ p.temp }}°</button>
        </div>
        <button v-if="sensor.running" class="stop" :disabled="busy || !canOperate" @click="send(false)">停止模拟{{ sensor.active ? '并撤销告警' : '' }}</button>
        <button v-else class="start" :disabled="busy || !canOperate || !target || !connected || fault" @click="send(true)">开始模拟</button>
      </section>
      <section class="camera">
        <h2><i></i>现场画面<span>QtCam · 01</span></h2>
        <Preview :event="sensor.triggeredAt" :active="!!(visible && !fault && sensor.active)" :allowed="canPreview"/>
        <div class="cam-note">{{ sensor.active ? '已定向发布至 ' + targetName : '温度告警时联动指定 Qt 终端' }}</div>
      </section>
      <section class="history">
        <h2><i></i>告警记录<span>{{ history.length ? '最近 ' + history.length + ' 条' : '暂无记录' }}</span></h2>
        <div class="record captions"><span>触发时间</span><span>温度</span><span>目标终端</span><span>状态</span></div>
        <div class="scroll">
          <div class="record" v-for="item in history" :key="item.id" :title="detail(item)">
            <time>{{ stamp(item.startedAt, true) }}</time>
            <b>{{ Number(item.temperature).toFixed(1) }}°</b>
            <span>{{ item.terminalName || item.terminalId }}</span>
            <span class="result" :class="{ hot: !item.endedAt }">{{ reason(item) }}</span>
          </div>
          <div v-if="!history.length" class="hint">首次达到告警温度后，记录会显示在这里</div>
        </div>
      </section>
      <section class="terminals">
        <h2><i></i>终端状态<span>{{ online }} / {{ devices.length }} 在线</span></h2>
        <div class="scroll">
          <div v-for="t in choices" :key="t.id" class="screen">
            <span class="screen-icon" :class="{up:t.online}"><el-icon><Monitor /></el-icon></span>
            <div class="screen-title"><strong :title="t.name">{{ t.name }}</strong>
              <small :title="t.title">{{ t.online ? t.title || '暂未选中通知' : '暂无心跳' }}</small>
            </div>
            <span :class="{ up: t.online }"><b></b>{{ t.online ? '在线' : '离线' }}</span>
          </div>
          <div class="hint" v-if="!devices.length">等待 Qt 展示端登录</div>
        </div>
      </section>
    </div>
    <footer><span>{{ topic }}</span><span v-if="sensor.active">当前告警开始于 {{ stamp(sensor.triggeredAt) }}</span>
      <span>最近上报　{{ stamp(sensor.lastSample) }}</span></footer>
  </div>
</template>

<script setup name="MediaMonitor">
import { DataAnalysis, FullScreen, Monitor } from '@element-plus/icons-vue'
import { checkPermi } from '@/utils/permission'
import { configureSimulator, getBoard } from '@/api/media/monitor'
import Trend from './Trend.vue'
import Preview from './Preview.vue'

const board = ref()
const fullscreen = ref(false)
const canOperate = checkPermi(['media:monitor:control'])
const canPreview = checkPermi(['media:monitor:preview'])
const sensor = ref({ high: 50, low: 45 })
const devices = ref([])
const history = ref([])
const topic = ref('')
const fault = ref(false)
const connected = ref(false)
const target = ref('')
const value = ref(26)
const busy = ref(false)
const editing = ref(false)
const visible = ref(false)
const presets = [{ name:'正常', temp:26 }, { name:'高温', temp:55 }, { name:'恢复', temp:40 }]
const temperature = computed(() => sensor.value.fresh && !fault.value ? sensor.value.readings?.at(-1)?.value : null)
const online = computed(() => devices.value.filter(t => t.online).length)
const choices = computed(() => [...devices.value].sort((a,b) => Number(b.online)-Number(a.online) || a.name.localeCompare(b.name, 'zh-CN')))
const targetName = computed(() => devices.value.find(t=>t.id===sensor.value.target)?.name || sensor.value.target)
const state = computed(() => fault.value ? '未连接' : !sensor.value.running ? '待启动' :
  !sensor.value.fresh ? '等待上报' : sensor.value.active ? '高温告警' : '正常')
function stamp(ms, date=false) {
  if (!ms) return '—'
  const d = new Date(ms)
  return (date ? d.toLocaleDateString('sv-SE').slice(5) + ' ' : '') + d.toTimeString().slice(0,8)
}
const reason = a => ({normal:'已恢复', stop:'手动停止', timeout:'上报超时', restart:'服务重启'})[a.reason] || '告警中'
const detail = a => (a.terminalName || a.terminalId) + ' · ' + reason(a) + (a.endedAt ? ' ' + stamp(a.endedAt, true) : '')
let task, clock, generation = 0
function schedule() {
  clearTimeout(clock)
  if (visible.value) clock = setTimeout(refresh, fault.value ? 10000 : 1000)
}
async function refresh() {
  if (busy.value || task || !visible.value) return
  clearTimeout(clock)
  const id = generation
  try {
    task = getBoard()
    const { data } = await task
    if (!visible.value || id !== generation) return
    fault.value = false
    sensor.value = data.sensor
    devices.value = data.terminals
    history.value = data.history
    connected.value = data.connected
    topic.value = data.topic
    if (data.sensor.running) {
      target.value = data.sensor.target
      if (!editing.value) value.value = data.sensor.setting
    } else if (!target.value) {
      target.value = data.terminals.find(t => t.online && t.name.startsWith('2号'))?.id || ''
    }
  } catch {
    if (id === generation) fault.value = true
  } finally {
    task = null
    schedule()
  }
}
async function send(running) {
  if (busy.value) return
  busy.value = true
  generation++
  try {
    const {data} = await configureSimulator({running, terminalId:target.value, temperature:Number(value.value)})
    sensor.value = data
    if (!running) value.value = 26
  } catch {
    value.value = sensor.value.setting
  } finally {
    busy.value = false
    schedule()
  }
}
function adjust(n) {
  editing.value = false
  value.value = Number(n)
  if (sensor.value.running) send(true)
}
function toggleFull() {
  if (document.fullscreenElement) document.exitFullscreen()
  else board.value.requestFullscreen()
}
function fullChanged() { fullscreen.value = document.fullscreenElement === board.value }
let mounted = false
function show() {
  visible.value = mounted && !document.hidden
  if (visible.value) refresh()
  else { clearTimeout(clock); generation++ }
}
function activate() { mounted = true; show() }
function deactivate() { mounted = false; show() }
onMounted(() => {
  document.addEventListener('fullscreenchange', fullChanged)
  document.addEventListener('visibilitychange', show)
  activate()
})
onActivated(activate)
onDeactivated(deactivate)
onBeforeUnmount(() => {
  deactivate()
  document.removeEventListener('visibilitychange', show)
  document.removeEventListener('fullscreenchange', fullChanged)
})
</script>

<style scoped lang="scss" src="./monitor.scss"></style>
