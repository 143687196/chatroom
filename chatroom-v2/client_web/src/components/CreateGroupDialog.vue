<template>
  <div class="dlg-overlay" @click.self="$emit('close')">
    <div class="dlg-box">
      <h3>创建群聊</h3>
      <input v-model="name" placeholder="群名称" />
      <div class="dlg-btns">
        <button @click="$emit('close')">取消</button>
        <button class="btn btn-blue" @click="submit">创建</button>
      </div>
      <p class="msg" v-if="msg">{{ msg }}</p>
    </div>
  </div>
</template>

<script setup>
import { ref } from 'vue'; import { ws } from '../services/websocket.js'
const emit = defineEmits(['close']); const name = ref(''); const msg = ref('')
function submit() {
  if (!name.value) return; ws.send({ type:'GROUP_CREATE', ext: name.value, req_id: ws.nextRid() })
  msg.value = '已发送创建请求'; setTimeout(()=>emit('close'), 800)
}
</script>
