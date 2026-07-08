<template>
  <div class="login-wrap">
    <div class="login-box">
      <h1>C++ 聊天室</h1>

      <!-- 登录模式 / 注册模式 共用账号密码区 -->
      <!-- 注册模式下账号由服务端分配，不需要用户填 -->
      <div class="row" v-if="mode === 'login'">
        <label>账号</label>
        <input v-model="account" placeholder="输入 6 位账号" />
      </div>
      <div class="row">
        <label>密码</label>
        <input v-model="password" type="password" placeholder="输入密码" />
      </div>
      <div class="row" v-if="mode === 'register'">
        <label>昵称</label>
        <input v-model="nickname" placeholder="给自己起个名字" />
      </div>

      <div class="btn-row">
        <button class="btn btn-blue" @click="submit" :disabled="loading">
          {{ loading ? '请稍候...' : (mode === 'login' ? '登录' : '注册') }}
        </button>
        <button class="btn btn-gray" @click="switchMode">
          {{ mode === 'login' ? '没有账号？去注册' : '已有账号？去登录' }}
        </button>
      </div>

      <p class="msg" v-if="message">{{ message }}</p>
    </div>
  </div>
</template>

<script setup>
import { ref } from 'vue'
import { ws } from '../services/websocket.js'

const emit  = defineEmits(['login-ok'])
const account  = ref('')
const password = ref('')
const nickname = ref('')
const mode     = ref('login')
const message  = ref('')
const loading  = ref(false)

function switchMode() {
  mode.value = mode.value === 'login' ? 'register' : 'login'
  message.value = ''
}

function submit() {
  // 基本校验
  if (mode.value === 'login' && !account.value)  { message.value = '请输入账号'; return }
  if (!password.value)                           { message.value = '请输入密码'; return }
  if (mode.value === 'register' && !nickname.value) { message.value = '请输入昵称'; return }

  loading.value = true
  message.value = ''

  const reqId = ws.nextRid()
  const msgType = mode.value === 'login' ? 'LOGIN_REQ' : 'REGISTER_REQ'
  const msgExt  = mode.value === 'login'
    ? account.value + ':' + password.value
    : password.value + ':' + nickname.value

  function handler(resp) {
    // req_id 用来匹配请求-响应
    if (resp.req_id !== reqId) return

    const ext = resp.ext || ''

    if (resp.type === 'LOGIN_RESP' && ext.startsWith('ok')) {
      const parts = ext.split(':')
      message.value = '登录成功！'
      emit('login-ok', { id: parseInt(parts[1]) || 0, account: parts[2] || account.value, nickname: parts[3] || '' })
    } else if (resp.type === 'REGISTER_RESP' && ext.startsWith('ok')) {
      const parts = ext.split(':')
      account.value = parts[1] || ''
      message.value = '注册成功！你的账号是: ' + account.value + '，请切换到登录'
      mode.value = 'login'
    } else if (ext.startsWith('fail')) {
      message.value = ext.substring(5) || '操作失败'
    }

    ws.messageHandlers = ws.messageHandlers.filter(h => h !== handler)
    loading.value = false
  }

  ws.onMessage(handler)
  ws.send({ type: msgType, ext: msgExt, req_id: reqId })

  // 超时兜底：5 秒没响应就恢复按钮
  setTimeout(() => {
    if (loading.value) {
      loading.value = false
      message.value = '请求超时，请确认服务端已启动'
      ws.messageHandlers = ws.messageHandlers.filter(h => h !== handler)
    }
  }, 5000)
}
</script>
