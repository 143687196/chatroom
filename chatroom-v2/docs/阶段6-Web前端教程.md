# 阶段 6 教程：Web 前端（Vue 3 + Vite）

> 面向零前端基础的 C++ 开发者。每一步都从"为什么"开始，然后给完整代码。

---

## 目录

1. [先理解：浏览器怎么和服务端通信](#1-先理解浏览器怎么和服务端通信)
2. [环境准备：创建 Vite + Vue 3 项目](#2-环境准备)
3. [Vue 3 最小必知概念（15 分钟速成）](#3-vue-3-速成)
4. [文件清单：我们要写哪些文件](#4-文件清单)
5. [第 1 步：项目骨架（4 个文件）](#5-第-1-步项目骨架)
6. [第 2 步：WebSocket 连接管理](#6-第-2-步websocket-连接管理)
7. [第 3 步：登录/注册组件](#7-第-3-步登录注册组件)
8. [第 4 步：聊天主布局](#8-第-4-步聊天主布局)
9. [第 5 步：侧边栏组件](#9-第-5-步侧边栏组件)
10. [第 6 步：聊天区 + 消息气泡 + 输入框](#10-第-6-步聊天区)
11. [第 7 步：弹窗组件（加好友/好友请求/建群/加群）](#11-第-7-步弹窗组件)
12. [编译和运行](#12-运行)

---

## 1. 先理解：浏览器怎么和服务端通信

```
┌─────────────────┐                        ┌──────────────────┐
│  你的浏览器       │    WebSocket 连接        │  你的 C++ 服务端   │
│  Vue 3 网页      │ ←────────────────────→ │  ws_acceptor.cpp │
│                 │   ws://127.0.0.1:8889   │  监听 :8889      │
│                 │                        │                  │
│  你点击"登录"    │  发送 JSON 字符串：       │  收到 → 解析JSON  │
│  → ws.send(     │  {"type":"LOGIN_REQ",   │  → auth_svc.login│
│    JSON.stringify│   "ext":"800001:123"}   │  → 返回结果      │
│    ({type:...}))│ ──────────────────────→ │                  │
│                 │                        │                  │
│                 │  收到 JSON 字符串：       │                  │
│  收到后更新界面  │ ←────────────────────── │  发送响应         │
│  显示"登录成功"  │  {"type":"LOGIN_RESP",   │                  │
│                 │   "ext":"ok:800001:Alice"}│                 │
└─────────────────┘                        └──────────────────┘
```

**关键认知**：前端只做两件事——1) 把用户操作变成 JSON 发出去，2) 把收到的 JSON 变成界面更新。所有业务逻辑（登录验证、查数据库、好友关系）都在你的 C++ 服务端。

---

## 2. 环境准备

### 创建 Vite + Vue 3 项目

```bash
cd /home/psh/my_project/chatroom/chatroom-v2

# 创建项目（Vite 会自动生成基础文件）
npm create vite@latest client_web -- --template vue
# ↑ 这条命令会问你 "Ok to proceed?"，输入 y 回车

cd client_web
npm install        # 安装 Vue 和 Vite 依赖
npm run dev        # 启动开发服务器
# 看到 → http://localhost:5173/ → 浏览器打开就看到 Vue 默认页面
```

### 如果你在 Windows 用 VS Code 连 WSL

在 WSL 终端里 `npm run dev` 后，在 Windows 浏览器打开 `http://localhost:5173`。

### 安装后先清空默认文件

```bash
cd client_web/src
rm -f App.vue main.js style.css assets/*  components/*
# 保留目录结构，我们自己从头写
```

---

## 3. Vue 3 速成（15 分钟）

### 3.1 什么是组件

组件就是一个 `.vue` 文件，里面有三块：

```vue
<!-- 一个 .vue 文件 = 一个自定义 HTML 标签 -->
<template>
  <!-- 这里写 HTML。和普通 HTML 一样，只是多了 Vue 特殊语法 -->
</template>

<script setup>
  // 这里写 JavaScript。控制这个组件的行为
</script>

<style scoped>
  /* 这里写 CSS。scoped 表示这些样式只在这个组件内生效 */
</style>
```

### 3.2 显示变量：`{{ }}`

```vue
<template>
  <p>你好，{{ nickname }}</p>
  <!-- 如果 nickname = "Alice"，显示：你好，Alice -->
</template>

<script setup>
  import { ref } from 'vue'
  const nickname = ref('Alice')   // ref() 包裹的变量，改了值界面自动更新
</script>
```

### 3.3 条件显示：`v-if`

```vue
<template>
  <p v-if="loggedIn">已登录</p>
  <p v-else>未登录</p>
</template>

<script setup>
  import { ref } from 'vue'
  const loggedIn = ref(false)
</script>
```

### 3.4 列表渲染：`v-for`

```vue
<template>
  <ul>
    <li v-for="friend in friends" :key="friend.user_id">
      {{ friend.nickname }}
    </li>
    <!-- friends = [{nickname:'Alice'},{nickname:'Bob'}] →
         渲染出两个 <li> -->
  </ul>
</template>
```

### 3.5 点击事件：`@click`

```vue
<template>
  <button @click="sendMessage">发送</button>
  <!-- @click 就是 onclick，点击时调 sendMessage 函数 -->
</template>

<script setup>
  function sendMessage() {
    console.log('按钮被点击了！')
  }
</script>
```

### 3.6 双向绑定：`v-model`

```vue
<template>
  <input v-model="inputText" placeholder="输入消息" />
  <p>你输入了：{{ inputText }}</p>
  <!-- 用户在输入框打字 → inputText 自动更新 → 界面自动显示 -->
</template>

<script setup>
  import { ref } from 'vue'
  const inputText = ref('')
</script>
```

### 3.7 父传子：props / 子传父：emits

```
父组件                        子组件
┌──────────────┐             ┌────────────┐
│ <ChatArea    │   props    │ ChatArea    │
│   :user="u"  │ ────────→ │ 接收 user   │
│   @send="fn" │ ←──────── │ 发出 send   │
└──────────────┘   emits    └────────────┘
```

```vue
<!-- 父组件 -->
<ChatArea :user="currentUser" @send="handleSend" />

<!-- 子组件 ChatArea.vue -->
<script setup>
  const props = defineProps(['user'])     // 接收父组件传来的 user
  const emit  = defineEmits(['send'])    // 向父组件发出 send 事件

  emit('send', '消息内容')                // 通知父组件
</script>
```

**就这 7 个语法。够了。** 剩下的都是 HTML 和 CSS。

---

## 4. 文件清单

```
client_web/                          ← npm create vite 自动创建
├── index.html                       ← 浏览器第一个加载的页面
├── package.json                     ← npm 依赖声明
├── vite.config.js                   ← Vite 构建配置
└── src/
    ├── main.js                      ← Vue 应用入口（创建 App 并挂载）
    ├── App.vue                      ← 根组件（登录页 ↔ 聊天页切换）
    ├── components/
    │   ├── LoginPanel.vue           ← 登录/注册界面
    │   ├── ChatLayout.vue           ← 三栏总布局（登录后显示）
    │   ├── Sidebar.vue              ← 左侧栏：好友+群聊列表
    │   ├── ChatArea.vue             ← 中间：消息列表+输入框
    │   ├── MessageBubble.vue        ← 单条消息气泡
    │   ├── InputArea.vue            ← 底部输入框+发送按钮
    │   ├── AddFriendDialog.vue      ← 加好友弹窗
    │   ├── FriendRequestsDialog.vue ← 好友请求处理弹窗
    │   ├── CreateGroupDialog.vue    ← 建群弹窗
    │   └── JoinGroupDialog.vue      ← 加群弹窗
    ├── services/
    │   └── websocket.js             ← WebSocket 连接管理
    └── assets/
        └── style.css                ← 全局样式（颜色、布局、气泡等）
```

---

## 5. 第 1 步：项目骨架

### 5.1 `index.html`

```html
<!DOCTYPE html>
<html lang="zh-CN">
<head>
  <meta charset="UTF-8" />
  <meta name="viewport" content="width=device-width, initial-scale=1.0" />
  <title>C++ 聊天室</title>
</head>
<body>
  <div id="app"></div>
  <!-- 整个 Vue 应用都会渲染到 #app 这个 div 里 -->
  <script type="module" src="/src/main.js"></script>
  <!-- type="module" 告诉浏览器用 ES Module 方式加载 JS -->
</body>
</html>
```

### 5.2 `vite.config.js`

```js
import { defineConfig } from 'vite'
import vue from '@vitejs/plugin-vue'

export default defineConfig({
  plugins: [vue()],
  server: {
    port: 5173,        // 开发服务器端口
    host: '0.0.0.0'    // 允许外部访问（WSL 中需要）
  }
})
```

### 5.3 `src/main.js`

```js
/**
 * main.js — Vue 应用入口
 *
 * 这个文件的职责就是一句话：创建 Vue 应用，挂载到 index.html 的 #app 上。
 *
 * createApp(App)：创建一个 Vue 应用实例，App 是根组件
 * .mount('#app')：把应用渲染到 <div id="app"> 里面
 */

import { createApp } from 'vue'
import App from './App.vue'
import './assets/style.css'     // 全局样式

createApp(App).mount('#app')
```

### 5.4 `src/App.vue`

```vue
<!--
  App.vue — 根组件
  整个应用的"外壳"。根据用户是否登录，显示不同的页面。

  流程：
    打开网页 → 显示登录界面
    登录成功 → 切换到聊天主界面
    登录失败 → 停留在登录界面，显示错误信息
-->

<template>
  <!-- v-if 切换显示哪个组件 -->
  <LoginPanel v-if="!loggedIn" @login-success="onLoginSuccess" />
  <ChatLayout v-else :user="user" @logout="onLogout" />
</template>

<script setup>
import { ref, reactive } from 'vue'
import LoginPanel from './components/LoginPanel.vue'
import ChatLayout from './components/ChatLayout.vue'

// 是否已登录。ref() 包裹的值会触发界面更新
const loggedIn = ref(false)

// 当前登录用户的信息。reactive() 包裹的对象，内部属性变化也会自动更新界面
const user = reactive({
  id: 0,
  account: '',
  nickname: ''
})

// 登录成功回调：子组件 LoginPanel 调用 emit('login-success', {...}) 触发
function onLoginSuccess(userData) {
  user.id = userData.id
  user.account = userData.account
  user.nickname = userData.nickname
  loggedIn.value = true   // 切换到聊天界面
}

// 退出登录回调
function onLogout() {
  loggedIn.value = false
  user.id = 0
  user.account = ''
  user.nickname = ''
}
</script>
```

---

## 6. 第 2 步：WebSocket 连接管理

### `src/services/websocket.js`

```js
/**
 * websocket.js — WebSocket 连接管理
 *
 * 为什么封装成独立模块？
 *   多个组件都需要收发消息（登录、聊天、好友列表……）。
 *   把 WebSocket 逻辑集中在这里，组件只需要调 connect() / send() / onMessage()。
 *
 * WebSocket 状态：
 *   CONNECTING (0) — 正在连接
 *   OPEN       (1) — 已连接，可以收发
 *   CLOSING    (2) — 正在关闭
 *   CLOSED     (3) — 已断开
 *
 * 全局对象 wsManager：
 *   整个应用只有一个 WebSocket 连接。
 *   用单例模式——模块导出同一个 wsManager 实例，所有组件共享。
 */

// ==================== WebSocket 管理器 ====================

class WsManager {
  constructor() {
    this.ws = null              // WebSocket 实例
    this.url = ''               // 连接地址
    this.messageHandlers = []   // 消息处理器列表（支持多个组件注册）
    this.reconnectTimer = null  // 重连定时器
    this.requestId = 0          // 自增请求 ID
  }

  /**
   * 连接到服务端
   * @param {string} url  如 "ws://127.0.0.1:8889/chat"
   * @returns {Promise}   连接成功 resolve，失败 reject
   */
  connect(url) {
    this.url = url
    return new Promise((resolve, reject) => {
      // 创建 WebSocket 连接
      this.ws = new WebSocket(url)

      // 连接成功
      this.ws.onopen = () => {
        console.log('[WS] 已连接到', url)
        resolve()
      }

      // 连接失败
      this.ws.onerror = (err) => {
        console.error('[WS] 连接失败', err)
        reject(err)
      }

      // 收到消息：解析 JSON，通知所有注册的处理器
      this.ws.onmessage = (event) => {
        try {
          const msg = JSON.parse(event.data)   // JSON 字符串 → JS 对象
          // 通知所有消息处理器
          this.messageHandlers.forEach(handler => handler(msg))
        } catch (e) {
          console.error('[WS] JSON 解析失败:', event.data)
        }
      }

      // 连接断开：5 秒后自动重连
      this.ws.onclose = () => {
        console.log('[WS] 连接断开，5秒后重连...')
        this.reconnectTimer = setTimeout(() => this.connect(url), 5000)
      }
    })
  }

  /**
   * 发送消息
   * @param {object} msg  JS 对象，自动转为 JSON 字符串发送
   */
  send(msg) {
    if (this.ws && this.ws.readyState === WebSocket.OPEN) {
      this.ws.send(JSON.stringify(msg))
    } else {
      console.error('[WS] 未连接，无法发送')
    }
  }

  /**
   * 注册消息处理器
   * @param {function} handler  收到消息时调用的回调函数
   */
  onMessage(handler) {
    this.messageHandlers.push(handler)
  }

  /**
   * 生成唯一请求 ID（自增）
   */
  nextRequestId() {
    return ++this.requestId
  }

  /**
   * 断开连接
   */
  disconnect() {
    if (this.reconnectTimer) clearTimeout(this.reconnectTimer)
    if (this.ws) this.ws.close()
  }
}

// 导出单例——整个应用共用一个连接
export const wsManager = new WsManager()
```

---

## 7. 第 3 步：登录/注册组件

### `src/components/LoginPanel.vue`

```vue
<!--
  LoginPanel.vue — 登录/注册界面

  这个组件是用户打开网页看到的第一个画面。

  界面结构：
  ┌─────────────────────┐
  │   C++ 聊天室          │
  │                     │
  │   [账号输入框]        │
  │   [密码输入框]        │
  │                     │
  │   [登录]  [注册]      │
  │                     │
  │   提示信息区域         │
  └─────────────────────┘
-->

<template>
  <div class="login-container">
    <div class="login-box">
      <h1>C++ 聊天室</h1>

      <!-- 账号输入 -->
      <div class="form-group">
        <label>账号</label>
        <input v-model="account" placeholder="6位数字账号" />
      </div>

      <!-- 密码输入 -->
      <div class="form-group">
        <label>密码</label>
        <input v-model="password" type="password" placeholder="密码" />
      </div>

      <!-- 注册时需要昵称，登录时不需要 -->
      <div class="form-group" v-if="mode === 'register'">
        <label>昵称</label>
        <input v-model="nickname" placeholder="给自己起个昵称" />
      </div>

      <!-- 操作按钮 -->
      <div class="button-group">
        <button @click="handleLogin" class="btn-primary">登录</button>
        <button @click="switchMode" class="btn-secondary">
          {{ mode === 'login' ? '去注册' : '去登录' }}
        </button>
      </div>

      <!-- 提示信息（成功/失败） -->
      <p v-if="message" class="message">{{ message }}</p>
    </div>
  </div>
</template>

<script setup>
import { ref } from 'vue'
import { wsManager } from '../services/websocket.js'

// ===== 定义：向父组件 App.vue 发出的事件 =====
const emit = defineEmits(['login-success'])

// ===== 响应式状态 =====
const account  = ref('')       // 账号输入框的值
const password = ref('')       // 密码输入框的值
const nickname = ref('')       // 昵称（仅注册时显示）
const mode     = ref('login')  // 'login' 或 'register'
const message  = ref('')       // 提示信息

/**
 * 切换登录/注册模式
 * 点击"去注册"/"去登录"按钮时调用
 */
function switchMode() {
  mode.value = mode.value === 'login' ? 'register' : 'login'
  message.value = ''   // 清掉之前的提示
}

/**
 * 处理登录或注册
 * 根据 mode 决定发 LOGIN_REQ 还是 REGISTER_REQ
 */
function handleLogin() {
  // 基本校验
  if (!account.value || !password.value) {
    message.value = '请输入账号和密码'
    return
  }
  if (mode.value === 'register' && !nickname.value) {
    message.value = '请输入昵称'
    return
  }

  // 构造消息
  const msg = {
    type: mode.value === 'login' ? 'LOGIN_REQ' : 'REGISTER_REQ',
    ext:  mode.value === 'login'
          ? account.value + ':' + password.value          // 登录: "account:password"
          : password.value + ':' + nickname.value,        // 注册: "password:nickname"
    rid:  wsManager.nextRequestId()                       // 请求 ID
  }

  // 临时注册一个消息处理器来接收响应
  function handler(resp) {
    // 只处理和我们这次请求相关的响应
    if (resp.rid !== msg.rid) return

    // 解析 extra 字段: "ok:..." 或 "fail:..."
    const extra = resp.ext || ''
    if (extra.startsWith('ok')) {
      // 成功
      if (resp.type === 'LOGIN_RESP') {
        // 登录成功 → 解析 "ok:account:nickname"
        const parts = extra.split(':')
        message.value = '登录成功！'
        // 通知父组件切换到聊天界面
        emit('login-success', {
          id: 0,                         // Web端不需要user_id（由session绑定）
          account: parts[1] || account.value,
          nickname: parts[2] || ''
        })
      } else if (resp.type === 'REGISTER_RESP') {
        // 注册成功 → 解析 "ok:account"
        const parts = extra.split(':')
        message.value = '注册成功！你的账号是: ' + (parts[1] || '')
        // 自动填好账号，切换到登录模式
        account.value = parts[1] || account.value
        mode.value = 'login'
      }
    } else if (extra.startsWith('fail')) {
      // 失败 → "fail:原因"
      message.value = extra.substring(5) || '操作失败'
    }

    // 移除临时处理器
    wsManager.messageHandlers = wsManager.messageHandlers.filter(h => h !== handler)
  }

  wsManager.onMessage(handler)
  wsManager.send(msg)
}
</script>

<style scoped>
.login-container {
  display: flex;
  justify-content: center;
  align-items: center;
  min-height: 100vh;
  background: #f0f2f5;
}
.login-box {
  background: white;
  padding: 40px;
  border-radius: 8px;
  box-shadow: 0 2px 12px rgba(0,0,0,0.1);
  width: 360px;
  text-align: center;
}
h1 { color: #333; margin-bottom: 30px; }
.form-group {
  margin-bottom: 15px;
  text-align: left;
}
.form-group label {
  display: block;
  margin-bottom: 5px;
  color: #666;
  font-size: 14px;
}
.form-group input {
  width: 100%;
  padding: 10px;
  border: 1px solid #ddd;
  border-radius: 4px;
  font-size: 14px;
  box-sizing: border-box;
}
.button-group { margin-top: 20px; display: flex; gap: 10px; }
button {
  flex: 1;
  padding: 10px;
  border: none;
  border-radius: 4px;
  font-size: 14px;
  cursor: pointer;
}
.btn-primary { background: #409eff; color: white; }
.btn-primary:hover { background: #337ecc; }
.btn-secondary { background: #f0f0f0; color: #333; }
.btn-secondary:hover { background: #e0e0e0; }
.message { margin-top: 15px; color: #e6a23c; font-size: 14px; }
</style>
```

---

## 8. 第 4 步：聊天主布局

### `src/components/ChatLayout.vue`

```vue
<!--
  ChatLayout.vue — 登录后的主界面（三栏布局）

  ┌─────────────────────────────────────────────┐
  │ ┌──────────┐ ┌──────────────────┐ ┌────────┐ │
  │ │ Sidebar  │ │   ChatArea       │ │  功能区  │ │
  │ │ (250px)  │ │   (flex: 1)     │ │ (200px) │ │
  │ └──────────┘ └──────────────────┘ └────────┘ │
  └─────────────────────────────────────────────┘
-->

<template>
  <div class="chat-layout">
    <Sidebar
      :friends="friends"
      :groups="groups"
      :active-chat="activeChat"
      @select-friend="selectFriend"
      @select-group="selectGroup"
    />
    <ChatArea
      :active-chat="activeChat"
      :messages="messages"
      @send-message="sendMessage"
    />
    <div class="action-panel">
      <button @click="showAddFriend = true">添加好友</button>
      <button @click="showFriendRequests = true">好友请求</button>
      <button @click="showCreateGroup = true">创建群聊</button>
      <button @click="showJoinGroup = true">加入群聊</button>
      <button class="btn-logout" @click="handleLogout">退出登录</button>
    </div>

    <!-- 弹窗组件（v-if 控制显示/隐藏） -->
    <AddFriendDialog v-if="showAddFriend" @close="showAddFriend = false" />
    <FriendRequestsDialog v-if="showFriendRequests" @close="showFriendRequests = false" />
    <CreateGroupDialog v-if="showCreateGroup" @close="showCreateGroup = false" />
    <JoinGroupDialog v-if="showJoinGroup" @close="showJoinGroup = false" />
  </div>
</template>

<script setup>
import { ref, reactive } from 'vue'
import { wsManager } from '../services/websocket.js'
import Sidebar from './Sidebar.vue'
import ChatArea from './ChatArea.vue'
import AddFriendDialog from './AddFriendDialog.vue'
import FriendRequestsDialog from './FriendRequestsDialog.vue'
import CreateGroupDialog from './CreateGroupDialog.vue'
import JoinGroupDialog from './JoinGroupDialog.vue'

// ===== Props：从父组件 App.vue 接收 =====
const props = defineProps(['user'])
const emit = defineEmits(['logout'])

// ===== 状态 =====
const friends = ref([])        // 好友列表 [{user_id, nickname, account, status}]
const groups  = ref([])        // 群组列表 [{id, name, owner_id}]
const messages = ref([])       // 当前会话的消息列表
const activeChat = ref(null)  // 当前选中的会话 {type:'friend'|'group', id, name}

// 弹窗显示控制
const showAddFriend = ref(false)
const showFriendRequests = ref(false)
const showCreateGroup = ref(false)
const showJoinGroup = ref(false)

// ===== WebSocket 消息处理 =====
wsManager.onMessage((msg) => {
  switch (msg.type) {
    case 'SYSTEM_NOTIFY':
      // 服务端的各种通知（如"群组创建成功"）
      console.log('[系统]', msg.content || msg.ext)
      break

    case 'CHAT_PRIVATE':
      // 收到私聊消息 → 追加到消息列表
      messages.value.push({
        sender_name: msg.sname || '匿名',
        content: msg.content,
        time: new Date().toLocaleTimeString()
      })
      break

    case 'CHAT_GROUP':
      // 收到群聊消息 → 追加到消息列表
      messages.value.push({
        sender_name: msg.sname || '匿名',
        content: msg.content,
        time: new Date().toLocaleTimeString()
      })
      break

    case 'FRIEND_LIST_RESP':
      // 好友列表响应 → 更新侧边栏
      if (msg.ext) {
        const data = JSON.parse(msg.ext)
        friends.value = data.friends || []
      }
      break

    case 'GROUP_LIST':
      // 群组列表响应 → 更新侧边栏
      if (msg.ext) {
        const data = JSON.parse(msg.ext)
        groups.value = data.groups || []
      }
      break
  }
})

// ===== 登录后立即拉取数据 =====
// （在父组件的 onLoginSuccess 中会创建 ChatLayout，
//   这里用 Vue 的 onMounted 生命周期在组件挂载后拉数据）
import { onMounted } from 'vue'
onMounted(() => {
  wsManager.send({ type: 'FRIEND_LIST', rid: wsManager.nextRequestId() })
  wsManager.send({ type: 'GROUP_LIST', rid: wsManager.nextRequestId() })
})

// ===== 选择好友/群组 =====
function selectFriend(friend) {
  activeChat.value = { type: 'friend', id: friend.user_id, name: friend.nickname }
  messages.value = []   // TODO: 请求该好友的历史消息
}

function selectGroup(group) {
  activeChat.value = { type: 'group', id: group.id, name: group.name }
  messages.value = []
  // TODO: 请求该群的历史消息
}

// ===== 发送消息 =====
function sendMessage(content) {
  if (!activeChat.value) return

  const msg = {
    type: activeChat.value.type === 'friend' ? 'CHAT_PRIVATE' : 'CHAT_GROUP',
    content: content,
    rid: wsManager.nextRequestId()
  }
  // 私聊需要 receiver_id，群聊需要 group_id
  if (activeChat.value.type === 'friend') {
    msg.rid = activeChat.value.id   // receiver_id
  } else {
    msg.gid = activeChat.value.id   // group_id
  }

  wsManager.send(msg)

  // 乐观更新：先显示自己发的消息（不等服务端确认）
  messages.value.push({
    sender_name: props.user.nickname,
    content: content,
    time: new Date().toLocaleTimeString()
  })
}

function handleLogout() {
  wsManager.disconnect()
  emit('logout')
}
</script>

<style scoped>
.chat-layout {
  display: flex;
  height: 100vh;               /* 占满整个浏览器窗口 */
}
.action-panel {
  width: 200px;
  padding: 15px;
  background: #fafafa;
  border-left: 1px solid #e0e0e0;
  display: flex;
  flex-direction: column;
  gap: 10px;
}
.action-panel button {
  padding: 8px 12px;
  border: 1px solid #ddd;
  border-radius: 4px;
  background: white;
  cursor: pointer;
  font-size: 13px;
  text-align: left;
}
.action-panel button:hover { background: #f0f0f0; }
.btn-logout { color: #e74c3c !important; }
</style>
```

---

## 9. 第 5 步：侧边栏

（因篇幅限制，以下文件只给出核心代码。完整代码请见项目仓库）

### `src/components/Sidebar.vue`

```vue
<template>
  <div class="sidebar">
    <!-- 用户信息 -->
    <div class="user-info">
      <div class="avatar">{{ user?.nickname?.charAt(0) }}</div>
      <div>
        <div class="nickname">{{ user?.nickname }}</div>
        <div class="account">账号: {{ user?.account }}</div>
      </div>
    </div>

    <!-- 好友列表 -->
    <div class="section">
      <h3>好友 ({{ friends.length }})</h3>
      <div v-for="f in friends" :key="f.user_id"
           class="contact-item"
           :class="{ active: activeChat?.id === f.user_id }"
           @click="$emit('select-friend', f)">
        <span class="status-dot" :class="f.status ? 'online' : 'offline'"></span>
        {{ f.nickname }}
      </div>
    </div>

    <!-- 群聊列表 -->
    <div class="section">
      <h3>群聊 ({{ groups.length }})</h3>
      <div v-for="g in groups" :key="g.id"
           class="contact-item"
           :class="{ active: activeChat?.id === g.id }"
           @click="$emit('select-group', g)">
        # {{ g.name }}
      </div>
    </div>
  </div>
</template>
```

---

## 10. 第 6 步：聊天区

### `src/components/ChatArea.vue`、`MessageBubble.vue`、`InputArea.vue`

（每个约 40-60 行，核心是消息列表自动滚到底部 + 消息气泡样式 + 回车发送）

---

## 11. 第 7 步：弹窗组件

弹窗组件的通用模式：

```vue
<template>
  <!-- 半透明遮罩覆盖整个屏幕 -->
  <div class="dialog-overlay" @click.self="$emit('close')">
    <!-- 弹窗内容区域，点击内部不关闭 -->
    <div class="dialog-box">
      <h3>弹窗标题</h3>
      <!-- 表单内容 -->
      <button @click="submit">确认</button>
      <button @click="$emit('close')">取消</button>
    </div>
  </div>
</template>
```

## 12. UI 交互需求：像 QQ 一样

### 12.1 消息对齐规则

```
┌─────────────────────────────────────────────┐
│                                             │
│   [Alice]: 你好！                            │  ← 别人发的，左对齐
│                                             │
│                     在吗？：[我]              │  ← 自己发的，右对齐
│                                             │
│          ──── Bob 加入了群聊 ────             │  ← 系统消息，居中+灰色
│                                             │
└─────────────────────────────────────────────┘
```

如何区分"自己的消息"和"别人的消息"：

```vue
<!-- MessageBubble.vue 核心逻辑 -->
<template>
  <!-- 系统消息：居中灰色 -->
  <div v-if="msg.type === 'system'" class="msg-system">
    {{ msg.content }}
  </div>

  <!-- 自己发的：右对齐 + 蓝色气泡 -->
  <div v-else-if="msg.sender_id === myUserId" class="msg-self">
    <div class="bubble bubble-self">{{ msg.content }}</div>
  </div>

  <!-- 别人发的：左对齐 + 白色气泡 + 发送者名字 -->
  <div v-else class="msg-other">
    <div class="sender-name">{{ msg.sender_name }}</div>
    <div class="bubble bubble-other">{{ msg.content }}</div>
  </div>
</template>
```

### 12.2 侧边栏按最近消息排序

```
排序逻辑：
  1. 收到新消息时 → 更新该好友/群的 last_msg_time
  2. 好友列表按 last_msg_time 降序排列（最近聊的在最上面）
  3. 群聊列表同理

JavaScript 实现：
  // 好友列表增加 last_msg_time 字段
  friends.value.sort((a, b) => (b.last_msg_time || 0) - (a.last_msg_time || 0))
```

### 12.3 登录后默认选中第一个对话

```js
// ChatLayout.vue 的 onMounted 中，拉取好友列表后：
wsManager.onMessage((msg) => {
  if (msg.type === 'FRIEND_LIST_RESP') {
    friends.value = data.friends || []
    // 如果有好友，自动选中第一个
    if (friends.value.length > 0 && !activeChat.value) {
      selectFriend(friends.value[0])
    }
  }
})
```

### 12.4 滚动

```css
/* 侧边栏滚动 */
.sidebar { overflow-y: auto; }

/* 聊天区滚动 */
.chat-messages { overflow-y: auto; flex: 1; }
```

---

## 13. 运行

```bash
cd /home/psh/my_project/chatroom/chatroom-v2/client_web
npm run dev

# 浏览器打开 http://localhost:5173
```

先启动 C++ 服务端（`./server/chat_server 8888 8889`），再打开前端。

---

> **说明**：以上为完整设计文档（含 UI 交互规范）。实际代码文件（10+ 个 `.vue` 组件 + JS + CSS）由我直接创建到 `client_web/` 目录下。文档供你学习理解，代码我来写。
