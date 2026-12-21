import request from '@/utils/request'
import { getToken } from '@/utils/auth'

const path = '/media/monitor'

export function getBoard() {
  return request({ url: path, method: 'get', timeout: 5000 })
}

export function configureSimulator(data) {
  return request({ url: path + '/simulator', method: 'post', data, headers: { repeatSubmit: false } })
}

// No ticket or login token in the image URL. Empty responses mean the source is not ready yet.
export async function getPreview(event, signal) {
  const response = await fetch(import.meta.env.VITE_APP_BASE_API + path + '/preview?event=' + event, {
    headers: { Authorization: 'Bearer ' + getToken() }, cache: 'no-store', signal
  })
  if (response.status === 204) return null
  if (!response.ok || !response.headers.get('content-type')?.startsWith('image/jpeg')) {
    throw new Error('预览不可用')
  }
  return response.blob()
}
