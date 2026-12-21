import { Aedes } from 'aedes'
import net from 'node:net'
import { randomBytes, timingSafeEqual } from 'node:crypto'
import { existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs'
import { fileURLToPath } from 'node:url'

const dir = new URL('../../.local/iot/', import.meta.url)
const config = new URL('mqtt.properties', dir)
mkdirSync(dir, { recursive: true })
if (!existsSync(config)) {
  const generated = randomBytes(32).toString('hex')
  writeFileSync(config, 'media.iot.enabled=true\nmedia.iot.password=' + generated + '\n', { flag: 'wx', mode: 0o600 })
}
const key = readFileSync(config, 'utf8').match(/^media\.iot\.password=([a-f0-9]{64})\r?$/m)?.[1]
if (!key) throw new Error('Missing MQTT credential in ' + fileURLToPath(config))
const topic = 'iot/room01/temperature'
const broker = await Aedes.createBroker({
  maximumPacketSize: 2048,
  authenticate(client, username, password, done) {
    const ok = ['sensor', 'collector'].includes(username) && password?.length === key.length &&
      timingSafeEqual(Buffer.from(key), password)
    if (ok) client.role = username
    done(null, !!ok)
  },
  authorizePublish(client, packet, done) {
    const allowed = client.role === 'sensor' && packet.topic === topic && !packet.retain && packet.payload.length <= 512
    done(allowed ? null : new Error('Invalid sensor publish'))
  },
  authorizeSubscribe(client, sub, done) {
    done(null, client.role === 'collector' && sub.topic === topic ? sub : null)
  }
})
net.createServer(broker.handle).listen(18883, '127.0.0.1', () => console.log('MQTT ready on 127.0.0.1:18883'))
