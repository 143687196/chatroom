<template>
  <div class="sidebar">
    <div class="user-bar">
      <div class="avatar">{{ user.nickname?.charAt(0) }}</div>
      <div><div class="name">{{ user.nickname }}</div><div class="account">账号: {{ user.account }}</div></div>
    </div>
    <div class="list">
      <div class="section" v-if="friends.length">
        <h3>好友 ({{ friends.length }})</h3>
        <div v-for="f in friends" :key="f.user_id" class="item"
             :class="{ active: active?.id===f.user_id && active?.type==='friend' }"
             @click="$emit('pick-friend',f)">
          <span class="dot" :class="f.status ? 'online' : 'offline'"></span>
          <span class="item-name">{{ f.nickname }}</span>
        </div>
      </div>
      <div class="section" v-if="groups.length">
        <h3>群聊 ({{ groups.length }})</h3>
        <div v-for="g in groups" :key="g.id" class="item"
             :class="{ active: active?.id===g.id && active?.type==='group' }"
             @click="$emit('pick-group',g)">
          <span class="item-name"># {{ g.name }}</span>
        </div>
      </div>
    </div>
  </div>
</template>

<script setup>
defineProps(['user','friends','groups','active'])
defineEmits(['pick-friend','pick-group'])
</script>

<style scoped>
.item-name { flex: 1; }
</style>
