<template>
  <div class="dlg-overlay" @click.self="$emit('close')">
    <div class="dlg-box">
      <h3>好友请求</h3>
      <div v-if="list.length===0" style="color:#999">暂无待处理请求</div>
      <div v-for="r in list" :key="r.request_id" class="dlg-row">
        <span>{{ r.nickname || r.from_nickname }} ({{ r.account || r.from_account }})</span>
        <div class="dlg-btns" style="margin:0">
          <button class="btn btn-blue" style="padding:4px 10px;font-size:12px" @click="handle(r.request_id,'accept')">同意</button>
          <button class="btn btn-gray" style="padding:4px 10px;font-size:12px" @click="handle(r.request_id,'reject')">拒绝</button>
        </div>
      </div>
      <div class="dlg-btns"><button @click="$emit('close')">关闭</button></div>
    </div>
  </div>
</template>

<script setup>
import { ref, onMounted } from 'vue'; import { ws } from '../services/websocket.js'
const emit = defineEmits(['close']); const list = ref([])
function load() {
  const reqId = ws.nextRid()
  function handler(resp) { if (resp.type==='FRIEND_PENDING_RESP' && resp.req_id===reqId) { const d=JSON.parse(resp.ext||'{}'); list.value=d.requests||[]; ws.messageHandlers=ws.messageHandlers.filter(h=>h!==handler) } }
  ws.onMessage(handler); ws.send({ type:'FRIEND_PENDING', req_id: reqId })
}
function handle(reqId, action) { ws.send({ type: action==='accept'?'FRIEND_ACCEPT':'FRIEND_REJECT', ext: String(reqId), req_id: ws.nextRid() }); load() }
onMounted(load)
</script>
