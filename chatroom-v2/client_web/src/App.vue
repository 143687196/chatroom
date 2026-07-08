<template>
  <LoginPanel v-if="!loggedIn" @login-ok="onLogin" />
  <ChatLayout v-else :user="user" @logout="onLogout" />
</template>

<script setup>
import { ref, reactive } from 'vue'
import LoginPanel from './components/LoginPanel.vue'
import ChatLayout from './components/ChatLayout.vue'
import { ws } from './services/websocket.js'

const loggedIn = ref(false)
const user = reactive({ id: 0, account: '', nickname: '' })

// 打开页面时先连 WebSocket（登录/注册都需要）
ws.connect('ws://' + window.location.hostname + ':8889/chat').catch(() => {
  alert('连接服务端失败，请确认服务端已启动（端口 8889）')
})

function onLogin(u) {
  // 登录成功 → 记录用户信息，切换到聊天界面
  user.id = u.id
  user.account = u.account
  user.nickname = u.nickname
  loggedIn.value = true
}

function onLogout() {
  ws.disconnect()
  loggedIn.value = false
}
</script>
