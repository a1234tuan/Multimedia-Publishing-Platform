import request from '@/utils/request'

export function listTerminals() {
  return request({ url: '/media/terminal/list', method: 'get' })
}
