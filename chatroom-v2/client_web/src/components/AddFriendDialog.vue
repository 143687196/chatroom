<template>
  <div class="dlg-overlay" @click.self="$emit('close')">
    <div class="dlg-box">
      <h3>添加好友</h3>
      <input v-model="target" placeholder="输入对方的 6 位账号" />
      <div class="dlg-btns">
        <button @click="$emit('close')">取消</button>
        <button class="btn btn-blue" @click="submit">发送请求</button>
      </div>
      <p class="msg" v-if="msg">{{ msg }}</p>
    </div>
  </div>
</template>

<script setup>
import { ref } from 'vue'; import { ws } from '../services/websocket.js'
const emit = defineEmits(['close']); const target = ref(''); const msg = ref('')
function submit() {
  if (!target.value) return; const reqId = ws.nextRid()
  function handler(resp) { if (resp.req_id===reqId) { msg.value = resp.ext==='ok' ? '已发送！' : (resp.ext||'').replace('fail:',''); ws.messageHandlers = ws.messageHandlers.filter(h=>h!==handler) } }
  ws.onMessage(handler); ws.send({ type:'FRIEND_ADD_REQ', ext: target.value, req_id: reqId })
}
</script>
