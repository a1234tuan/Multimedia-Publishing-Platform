import request from '@/utils/request'

const path = '/media/publication'

export function listPublications(query) {
  return request({ url: path + '/list', method: 'get', params: query })
}

export function saveDraft(data) {
  return request({ url: path, method: 'post', data })
}

export function saveLiveDraft(data) {
  return request({ url: path + '/live', method: 'post', data })
}

export function editText(id, data) {
  return request({ url: `${path}/${id}`, method: 'put', data })
}

export function saveMediaDraft(type, title, content, file, targetTerminalId) {
  const data = new FormData()
  data.append('title', title)
  data.append('content', content)
  data.append('file', file)
  if (targetTerminalId) {
    data.append('targetTerminalId', targetTerminalId)
  }
  return request({
    url: path + (type === 'video' ? '/videos' : '/images'),
    method: 'post',
    data,
    timeout: 120000,
    headers: { 'Content-Type': 'multipart/form-data' }
  })
}

export function editMedia(type, id, data) {
  return request({ url: `${path}/${id}/${type}`, method: 'put', data })
}

export function publishNotice(id, expectedVersion) {
  return request({ url: `${path}/${id}/publish`, method: 'post', data: { expectedVersion } })
}

export function withdrawNotice(id, expectedVersion) {
  return request({ url: `${path}/${id}/withdraw`, method: 'post', data: { expectedVersion } })
}
