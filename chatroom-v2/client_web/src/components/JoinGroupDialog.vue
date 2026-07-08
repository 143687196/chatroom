<template>
  <div class="dlg-overlay" @click.self="$emit('close')">
    <div class="dlg-box">
      <h3>加入群聊</h3>
      <input v-model="gid" placeholder="输入群 ID" />
      <div class="dlg-btns">
        <button @click="$emit('close')">取消</button>
        <button class="btn btn-blue" @click="submit">加入</button>
      </div>
      <p class="msg" v-if="msg">{{ msg }}</p>
    </div>
  </div>
</template>

<script setup>
import { ref } from 'vue'; import { ws } from '../services/websocket.js'
const emit = defineEmits(['close']); const gid = ref(''); const msg = ref('')
function submit() {
  if (!gid.value) return; ws.send({ type:'GROUP_JOIN', gid: parseInt(gid.value), req_id: ws.nextRid() })
  msg.value = '已发送加入请求'; setTimeout(()=>emit('close'), 800)
}
</script>
