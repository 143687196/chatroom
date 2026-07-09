<template>
  <div class="layout">
    <Sidebar :user="user" :friends="friends" :groups="groups" :active="activeChat"
             @pick-friend="pickFriend" @pick-group="pickGroup" />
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
import { ref, onMounted, onUnmounted, nextTick } from 'vue'
import { ws } from '../services/websocket.js'
import Sidebar from './Sidebar.vue'
import MessageBubble from './MessageBubble.vue'
import InputArea from './InputArea.vue'
import AddFriendDialog from './AddFriendDialog.vue'
import FriendRequestsDialog from './FriendRequestsDialog.vue'
import CreateGroupDialog from './CreateGroupDialog.vue'
import JoinGroupDialog from './JoinGroupDialog.vue'

const props = defineProps(['user'])
const friends   = ref([])
const groups    = ref([])
const messages  = ref([])
const activeChat = ref(null)
const msgBox    = ref(null)

const showAdd = ref(false); const showReq = ref(false)
const showCGrp = ref(false); const showJGrp = ref(false)

let refreshTimer = null

function scrollBottom() {
  nextTick(() => { if (msgBox.value) msgBox.value.scrollTop = msgBox.value.scrollHeight })
}

/** 收到消息 */
ws.onMessage((msg) => {
  switch (msg.type) {
    case 'PING': ws.send({ type: 'PONG' }); return

    case 'FRIEND_LIST_RESP': {
      const d = JSON.parse(msg.ext || '{}')
      const newList = d.friends || []
      // 合并旧的 last_time（服务端返回的列表里没有这个字段）
      const oldMap = {}
      friends.value.forEach(f => { oldMap[f.user_id] = f.last_time })
      newList.forEach(f => { if (oldMap[f.user_id]) f.last_time = oldMap[f.user_id] })
      friends.value = [...newList].sort((a,b) => (b.last_time||0) - (a.last_time||0))
      if (!activeChat.value && friends.value.length) pickFriend(friends.value[0])
      break
    }

    case 'GROUP_LIST': {
      groups.value = (JSON.parse(msg.ext || '{}')).groups || []
      break
    }

    case 'CHAT_PRIVATE':
    case 'CHAT_GROUP': {
      const isGroup = msg.type === 'CHAT_GROUP'
      const senderId = msg.sid || 0
      const senderName = msg.sname || '匿名'
      const content = msg.content
      const time = new Date().toLocaleTimeString()
      const chatId = isGroup ? msg.gid : (senderId === props.user.id ? msg.rid : senderId)
      const chatType = isGroup ? 'group' : 'friend'

      // 更新对应会话的 last_time
      if (isGroup) {
        const g = groups.value.find(x => x.id === chatId)
        if (g) g.last_time = Date.now()
        groups.value = [...groups.value].sort((a,b) => (b.last_time||0) - (a.last_time||0))
      } else {
        const f = friends.value.find(x => x.user_id === chatId)
        if (f) f.last_time = Date.now()
        friends.value = [...friends.value].sort((a,b) => (b.last_time||0) - (a.last_time||0))
      }

      // 只显示当前会话的消息
      if (activeChat.value && activeChat.value.type === chatType && activeChat.value.id === chatId) {
        messages.value.push({ type: 'chat', sender_id: senderId, sender_name: senderName, content, time })
        scrollBottom()
      }
      break
    }

    case 'SYSTEM_NOTIFY': {
      const txt = msg.content || msg.ext || ''
      messages.value.push({ type: 'system', content: txt })
      scrollBottom()
      // 群组/好友变动 → 刷新列表
      if (txt.includes('群组') || txt.includes('加入') || txt.includes('创建') ||
          txt.includes('好友') || txt.includes('请求')) {
        ws.send({ type: 'GROUP_LIST', req_id: ws.nextRid() })
        ws.send({ type: 'FRIEND_LIST', req_id: ws.nextRid() })
      }
      break
    }

    case 'HISTORY_RESP':
      if (msg.ext) {
        try {
          const data = JSON.parse(msg.ext)
          messages.value = (data.messages || []).map(m => ({
            type: 'chat', sender_id: m.sender_id||0, sender_name: m.sender_name||'', content: m.content, time: m.time||''
          }))
          scrollBottom()
        } catch(e) {}
      }
      break
  }
})

onMounted(() => {
  ws.send({ type: 'FRIEND_LIST', req_id: ws.nextRid() })
  ws.send({ type: 'GROUP_LIST', req_id: ws.nextRid() })
  // 每 4 秒刷新好友列表（实时更新在线状态）
  refreshTimer = setInterval(() => {
    ws.send({ type: 'FRIEND_LIST', req_id: ws.nextRid() })
    ws.send({ type: 'GROUP_LIST', req_id: ws.nextRid() })
  }, 4000)
})

onUnmounted(() => { if (refreshTimer) clearInterval(refreshTimer) })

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
  const m = { type: t==='friend'?'CHAT_PRIVATE':'CHAT_GROUP', content }
  if (t === 'friend') m.rid = activeChat.value.id
  else m.gid = activeChat.value.id
  ws.send(m)
  const now = new Date().toLocaleTimeString()
  messages.value.push({ type: 'chat', sender_id: props.user.id, sender_name: props.user.nickname, content, time: now })
  // 更新 last_time + 排序
  if (t === 'friend') {
    const f = friends.value.find(x => x.user_id === activeChat.value.id)
    if (f) f.last_time = Date.now()
    friends.value = [...friends.value].sort((a,b) => (b.last_time||0) - (a.last_time||0))
  } else {
    const g = groups.value.find(x => x.id === activeChat.value.id)
    if (g) g.last_time = Date.now()
    groups.value = [...groups.value].sort((a,b) => (b.last_time||0) - (a.last_time||0))
  }
  scrollBottom()
}
</script>
