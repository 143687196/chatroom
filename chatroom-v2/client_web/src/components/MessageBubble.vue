<template>
  <!-- 系统消息 -->
  <div v-if="msg.type === 'system'" class="msg-row msg-system"><span class="sys-text">{{ msg.content }}</span></div>

  <!-- 普通消息 -->
  <div v-else class="msg-row" :class="msg.sender_id === myId ? 'msg-self' : 'msg-other'">
    <div class="bubble" :class="msg.sender_id === myId ? 'bubble-self' : 'bubble-other'">
      <div v-if="msg.sender_id !== myId && msg.sender_name" class="sender">{{ msg.sender_name }}</div>
      <div class="msg-content">{{ msg.content }}</div>
      <div class="msg-time">{{ msg.time || '' }}</div>
    </div>
  </div>
</template>

<script setup>
defineProps(['msg','myId','myName'])
</script>

<style scoped>
.msg-content { margin-bottom: 2px; }
.msg-time { font-size: 11px; opacity: .6; text-align: right; }
</style>
