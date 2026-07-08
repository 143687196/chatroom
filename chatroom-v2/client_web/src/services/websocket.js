/**
 * WebSocket 连接管理器（单例）
 */
class WsManager {
  constructor() {
    this.ws = null
    this.url = ''
    this.messageHandlers = []
    this.requestId = 0
    this.reconnectCount = 0      // 重连计数
    this.reconnectMax   = 5      // 最多重连 5 次
    this.manualClose    = false  // 是否手动断开（手动断开不重连）
  }

  connect(url) {
    this.url = url
    return new Promise((resolve, reject) => {
      this.ws = new WebSocket(url)
      this.ws.onopen = () => {
        console.log('[WS] 已连接', url)
        this.reconnectCount = 0   // 连接成功，重置计数
        resolve()
      }
      this.ws.onerror = (e) => { console.error('[WS] 连接失败', e); reject(e) }
      this.ws.onmessage = (event) => {
        try {
          this.messageHandlers.forEach(fn => fn(JSON.parse(event.data)))
        } catch (e) { /* 忽略非 JSON */ }
      }
      this.ws.onclose = () => {
        if (this.manualClose) return  // 手动断开不重连
        this.reconnectCount++
        if (this.reconnectCount > this.reconnectMax) {
          console.log('[WS] 已达最大重连次数，停止重连')
          return
        }
        console.log('[WS] 断开，5s 后重连 (第' + this.reconnectCount + '次)')
        setTimeout(() => this.connect(url), 5000)
      }
    })
  }

  send(obj) {
    if (this.ws && this.ws.readyState === WebSocket.OPEN) {
      this.ws.send(JSON.stringify(obj))
    }
  }

  onMessage(fn) { this.messageHandlers.push(fn) }

  nextRid() { return ++this.requestId }

  disconnect() {
    this.manualClose = true
    if (this.ws) this.ws.close()
  }
}

export const ws = new WsManager()
