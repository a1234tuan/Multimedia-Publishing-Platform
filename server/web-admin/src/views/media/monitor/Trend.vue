<template>
  <div class="trend">
    <div class="plot" ref="plot" role="img" aria-label="最近两分钟温度随时间变化，含告警与恢复线"></div>
    <div v-if="!points.length" class="empty">开始模拟后，这里会显示实时温度</div>
  </div>
</template>

<script setup>
import { init, use, graphic } from 'echarts/core'
import { LineChart } from 'echarts/charts'
import { GridComponent, TooltipComponent, MarkLineComponent } from 'echarts/components'
import { CanvasRenderer } from 'echarts/renderers'
use([LineChart, GridComponent, TooltipComponent, MarkLineComponent, CanvasRenderer])

const props = defineProps({ sensor: { type: Object, required: true } })
const points = computed(() => props.sensor.readings || [])
const plot = ref()
let chart, observer
const clock = ms => new Date(ms).toTimeString().slice(3,8)

function update() {
  if (!chart) return
  const s = props.sensor
  const end = s.lastSample || s.now || Date.now()
  const color = s.active ? '#ff9367' : '#32e4d0'
  const line = []
  for (const r of points.value) {
    if (line.length && r.time - line[line.length-1][0] > 3000) line.push([r.time-1, null])
    line.push([r.time, r.value])
  }
  chart.setOption({
    animation: false, grid: { left: 34, right: 24, top: 16, bottom: 28 },
    tooltip: { trigger: 'axis', confine: true, backgroundColor: '#0c263b', borderColor: '#355473',
      textStyle: { color: '#fff' }, formatter: ([p]) => p ? clock(p.value[0]) + '　' + p.value[1] + ' ℃' : '' },
    xAxis: { type: 'value', min: end - 120000, max: end, interval: 30000,
      axisLabel: { formatter: clock, color: '#91aec5', hideOverlap: true }, axisTick: { show: false },
      splitLine: { show: false }, axisLine: { lineStyle: { color: '#2a485f' } } },
    yAxis: { type: 'value', min: 0, max: Math.max(70, Math.ceil(Math.max(0, ...points.value.map(p => p.value))/10)*10),
      interval: 10, axisLabel: { color: '#91aec5' }, splitLine: { lineStyle: { color: '#1b394e', type: 'dashed' } } },
    series: [{ type:'line', data: line, showSymbol: line.length === 1, symbol: 'circle', symbolSize: 7,
      lineStyle: { width: 2.6, color }, itemStyle: { color },
      areaStyle: { color: new graphic.LinearGradient(0,0,0,1,[{offset:0,color:color+'55'},{offset:1,color:color+'04'}]) },
      markLine: { silent:true, symbol:'none', label:{ show:false }, lineStyle:{width:1.4,type:'dashed'},
        data:[{yAxis:s.high || 50, lineStyle:{color:'#f58c67'}},{yAxis:s.low || 45, lineStyle:{color:'#65aaff'}}] }
    }]
  })
}
onMounted(() => {
  chart = init(plot.value, null, {renderer:'canvas'})
  observer = new ResizeObserver(() => chart?.resize())
  observer.observe(plot.value)
  update()
})
watch(() => props.sensor, update)
onBeforeUnmount(() => { observer?.disconnect(); chart?.dispose(); chart=null })
</script>

<style scoped>
.trend { position: relative; flex: 1; min-height: 175px }
.plot { position: absolute; inset: 0 }
.empty { position: absolute; inset: 59% 0 auto; color: #9cb9cc; font-size: 13px; text-align: center; pointer-events:none }
</style>
