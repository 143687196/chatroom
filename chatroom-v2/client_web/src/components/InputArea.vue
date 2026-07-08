<template>
  <div class="input-area">
    <input v-model="text" @keyup.enter="send" placeholder="输入消息，按回车发送" />
    <button @click="send">发送</button>
  </div>
</template>

<script setup>
import { ref } from 'vue'
const emit = defineEmits(['send'])
const text = ref('')
function send() { if (text.value.trim()) { emit('send', text.value); text.value = '' } }
</script>
