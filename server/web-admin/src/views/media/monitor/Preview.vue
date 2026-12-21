<template>
  <div class="feed">
    <img v-if="url" :src="url" alt="告警摄像头实时预览" />
    <div v-else class="standby">
      <el-icon :size="35"><VideoCamera /></el-icon>
      <strong>{{ caption }}</strong>
      <small v-if="active && allowed">请确认手机已推流，检查中继与播放服务</small>
      <small v-else-if="!active">告警触发后自动接入 QtCam</small>
    </div>
    <div class="corner"></div>
    <span v-if="url" class="tag">● 实时预览</span>
  </div>
</template>

<script setup>
import { VideoCamera } from '@element-plus/icons-vue'
import { getPreview } from '@/api/media/monitor'
const props = defineProps({ event: Number, active: Boolean, allowed: Boolean })
const url = ref('')
const failed = ref(false)
const caption = computed(() => !props.active ? '摄像头待命' :
  !props.allowed ? '当前账号无预览权限' : failed.value ? '正在重试预览' : '等待直播画面')
function release() {
  if (url.value) URL.revokeObjectURL(url.value)
  url.value = ''
}
watch(() => [props.event, props.active, props.allowed], ([event, active, allowed], old, onCleanup) => {
  failed.value = false
  if (!active || !event || !allowed) return
  let timer
  const ctrl = new AbortController()
  onCleanup(() => { clearTimeout(timer); ctrl.abort(); release() })
  async function read() {
    try {
      const blob = await getPreview(event, ctrl.signal)
      if (ctrl.signal.aborted) return
      release()
      failed.value = false
      if (blob) url.value = URL.createObjectURL(blob)
    } catch {
      if (ctrl.signal.aborted) return
      release()
      failed.value = true
    }
    timer = setTimeout(read, url.value ? 360 : 1200)
  }
  read()
}, { immediate: true })
</script>
<style scoped>
.feed { position:relative; flex:1; min-height:155px; overflow:hidden; border-radius:8px; background:#061622; display:grid; place-items:center }
img { width:100%; height:100%; position:absolute; object-fit:contain }
.standby { position:absolute; inset:0; display:flex; flex-direction:column; align-items:center; justify-content:center; gap:9px; text-align:center; padding:12px; color:#8cabbe; background-image:linear-gradient(#1733444f 1px,transparent 1px),linear-gradient(90deg,#1733444f 1px,transparent 1px); background-size:22px 22px }
.standby strong {font-size:14px;color:#c9dceb}
.corner { position:absolute; inset:10px; pointer-events:none; border:1px solid #478095;clip-path:polygon(0 0,16px 0,16px 16px,calc(100% - 16px) 16px,calc(100% - 16px) 0,100% 0,100% 16px,calc(100% - 16px) 16px,calc(100% - 16px) calc(100% - 16px),100% calc(100% - 16px),100% 100%,calc(100% - 16px) 100%,calc(100% - 16px) calc(100% - 16px),16px calc(100% - 16px),16px 100%,0 100%,0 calc(100% - 16px),16px calc(100% - 16px),16px 16px,0 16px) }
.tag {position:absolute;top:10px;left:12px;background:#061622da;color:#54f3c7;padding:5px 8px;font-size:12px;border-radius:4px}
</style>
