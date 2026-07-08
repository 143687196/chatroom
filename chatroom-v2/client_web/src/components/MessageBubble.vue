<template>
  <!-- 系统消息：居中灰色 -->
  <div v-if="msg.type === 'system'" class="msg-row msg-system">
    <span class="sys-text">{{ msg.content }}</span>
  </div>

  <!-- 普通消息 -->
  <div v-else class="msg-row" :class="msg.sender_id === myId ? 'msg-self' : 'msg-other'">
    <div class="bubble" :class="msg.sender_id === myId ? 'b-self' : 'b-other'">
      <div v-if="msg.sender_id !== myId && msg.sender_name" class="sender">{{ msg.sender_name }}</div>
      {{ msg.content }}
    </div>
  </div>
</template>

<script setup>
defineProps(['msg','myId','myName'])
</script>

<style scoped>
.msg-row { display: flex; margin-bottom: 16px; }
.msg-self { justify-content: flex-end; }
.msg-other { justify-content: flex-start; }
.msg-system { justify-content: center; }
.sys-text { background: #ececec; color: #999; font-size: 12px; padding: 4px 10px; border-radius: 4px; }
.sender { font-size: 12px; color: #999; margin-bottom: 3px; }
.bubble { max-width: 60%; padding: 10px 14px; border-radius: 8px; line-height: 1.5; word-break: break-all; font-size: 14px; }
.b-self { background: #409eff; color: #fff; border-bottom-right-radius: 2px; }
.b-other { background: #fff; border-bottom-left-radius: 2px; box-shadow: 0 1px 2px rgba(0,0,0,.05); }
</style>
