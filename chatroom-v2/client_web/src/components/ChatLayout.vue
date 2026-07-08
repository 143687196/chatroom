<template>
  <div class="layout">
    <Sidebar :user="user" :friends="friends" :groups="groups" :active="activeChat" @pick-friend="pickFriend" @pick-group="pickGroup" />
    <div class="chat-area">
      <div class="chat-header">{{ activeChat ? activeChat.name : '请选择一个会话' }}</div>
      <div class="chat-messages" ref="msgBox">
        <MessageBubble v-for="(m,i) in messages" :key="i" :msg="m" :myId="user.id" :myName="user.nickname" />
      </div>
      <InputArea v-if="activeChat" @send="sendMsg" />
    </div>
    <div class="actions">
      <button @click="showAdd=true">添加好友</button>
      <button @click="showReq=true">好友请求</button>
      <button @click="showCGrp=true">创建群聊</button>
      <button @click="showJGrp=true">加入群聊</button>
      <button class="btn-out" @click="$emit('logout')">退出登录</button>
    </div>
    <AddFriendDialog v-if="showAdd" @close="showAdd=false" />
    <FriendRequestsDialog v-if="showReq" @close="showReq=false" />
    <CreateGroupDialog v-if="showCGrp" @close="showCGrp=false" />
    <JoinGroupDialog v-if="showJGrp" @close="showJGrp=false" />
  </div>
</template>

<script setup>
import { ref, reactive, onMounted, nextTick, watch } from 'vue'
import { ws } from '../services/websocket.js'
import Sidebar from './Sidebar.vue'
import MessageBubble from './MessageBubble.vue'
import InputArea from './InputArea.vue'
import AddFriendDialog from './AddFriendDialog.vue'
import FriendRequestsDialog from './FriendRequestsDialog.vue'
import CreateGroupDialog from './CreateGroupDialog.vue'
import JoinGroupDialog from './JoinGroupDialog.vue'

const props = defineProps(['user'])
const friends = ref([])
const groups  = ref([])
const messages= ref([])
const activeChat = ref(null)
const msgBox = ref(null)

const showAdd = ref(false); const showReq = ref(false)
const showCGrp = ref(false); const showJGrp = ref(false)

/** 滚动到底部 */
function scrollBottom() {
  nextTick(() => { if (msgBox.value) msgBox.value.scrollTop = msgBox.value.scrollHeight })
}

/** 收到消息 */
ws.onMessage((msg) => {
  switch (msg.type) {
    case 'PING':
      // 服务端发来应用层心跳 → 立即回复 PONG
      ws.send({ type: 'PONG' })
      return
    case 'FRIEND_LIST_RESP': {
      const d = JSON.parse(msg.ext || '{}'); friends.value = d.friends || []
      // 排序：有 last_time 的在前，没有的在后
      friends.value.sort((a,b) => (b.last_time||0) - (a.last_time||0))
      if (!activeChat.value && friends.value.length) pickFriend(friends.value[0])
      break
    }
    case 'GROUP_LIST': {
      const d = JSON.parse(msg.ext || '{}'); groups.value = d.groups || []
      break
    }
    case 'CHAT_PRIVATE':
    case 'CHAT_GROUP':
      messages.value.push({
        type: 'chat', sender_id: msg.sid || 0, sender_name: msg.sname || '匿名',
        content: msg.content, time: new Date().toLocaleTimeString()
      })
      // 更新 last_time 用于排序
      const fid = msg.sid
      const f = msg.type === 'CHAT_PRIVATE' ? friends.value.find(x => x.user_id === fid || x.user_id === msg.rid)
                : groups.value.find(x => x.id === msg.gid)
      if (f) { f.last_time = Date.now(); friends.value.sort((a,b)=>(b.last_time||0)-(a.last_time||0)) }
      scrollBottom()
      break
    case 'SYSTEM_NOTIFY':
      messages.value.push({ type: 'system', content: msg.content || msg.ext || '' })
      scrollBottom()
      // 群组变动通知 → 刷新群列表
      if ((msg.content||'').includes('群组') || (msg.content||'').includes('加入') || (msg.content||'').includes('创建')) {
        ws.send({ type: 'GROUP_LIST', req_id: ws.nextRid() })
      }
      break
    case 'HISTORY_RESP':
      // 历史消息响应 → 填充到 messages（反转后）
      if (msg.ext) {
        try {
          const data = JSON.parse(msg.ext)
          const msgs = data.messages || []
          messages.value = msgs.map(m => ({
            type: 'chat', sender_id: m.sender_id || 0,
            sender_name: m.sender_name || '', content: m.content,
            time: m.time || ''
          }))
          scrollBottom()
        } catch(e) {}
      }
      break
    case 'FRIEND_PENDING_RESP':
    case 'FRIEND_LIST_RESP': break
    case 'ONLINE_USERS_RESP': break
  }
})

onMounted(() => {
  ws.send({ type: 'FRIEND_LIST', req_id: ws.nextRid() })
  ws.send({ type: 'GROUP_LIST', req_id: ws.nextRid() })
})

// 切换会话时请求历史记录
function pickFriend(f) {
  activeChat.value = { type: 'friend', id: f.user_id, name: f.nickname }
  messages.value = []
  ws.send({ type: 'HISTORY_REQ', ext: JSON.stringify({ target_id: f.user_id, is_group: false, limit: 30 }), req_id: ws.nextRid() })
}
function pickGroup(g) {
  activeChat.value = { type: 'group', id: g.id, name: g.name }
  messages.value = []
  ws.send({ type: 'HISTORY_REQ', ext: JSON.stringify({ target_id: g.id, is_group: true, limit: 30 }), req_id: ws.nextRid() })
}


function sendMsg(content) {
  if (!activeChat.value) return
  const t = activeChat.value.type
  const msg = { type: t==='friend'?'CHAT_PRIVATE':'CHAT_GROUP', content }
  if (t === 'friend') msg.rid = activeChat.value.id    // receiver_id
  else msg.gid = activeChat.value.id                    // group_id
  ws.send(msg)
  messages.value.push({ type: 'chat', sender_id: props.user.id, sender_name: props.user.nickname, content,
                        time: new Date().toLocaleTimeString() })
  scrollBottom()
}
</script>
