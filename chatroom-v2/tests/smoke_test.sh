#!/bin/bash
# ============================================================
#  聊天室 v2.0 全自动冒烟测试
#  使用方式：bash tests/smoke_test.sh
# ============================================================

cd "$(dirname "$0")/.."
BUILD_DIR="build"

GREEN='\033[0;32m'; RED='\033[0;31m'; NC='\033[0m'
PASS=0; FAIL=0
pass() { echo -e "  ${GREEN}✓ $1${NC}"; PASS=$((PASS+1)); }
fail() { echo -e "  ${RED}✗ $1${NC}"; FAIL=$((FAIL+1)); }

# ==================== 清理 + 编译 + 启动 ====================
echo "========== 启动 =========="
pkill chat_server 2>/dev/null || true
sleep 0.5
mysql -u chat -p123456 chatroom -e "DELETE FROM messages; DELETE FROM group_members; DELETE FROM \`groups\`; DELETE FROM users;" 2>/dev/null

cd $BUILD_DIR
cmake .. -DCMAKE_BUILD_TYPE=Debug > /dev/null 2>&1
make -j$(nproc) > /dev/null 2>&1

./server/chat_server > /tmp/srv.log 2>&1 &
SRV=$!; sleep 3
grep -q "服务器已启动" /tmp/srv.log && pass "服务端启动" || { fail "启动失败"; exit 1; }

run_client() { printf "$1" | timeout 10 ./client_terminal/chat_client 127.0.0.1 8888 > "$2" 2>&1 || true; }

# ==================== 注册 ====================
echo "========== 注册 =========="

run_client '2\ntest123\nAlice\n0\n' /tmp/reg_a.log
grep -q "注册成功" /tmp/reg_a.log && pass "Alice 注册" || { fail "Alice 注册失败"; cat /tmp/reg_a.log; }

run_client '2\ntest456\nBob\n0\n' /tmp/reg_b.log
grep -q "注册成功" /tmp/reg_b.log && pass "Bob 注册" || fail "Bob 注册失败"

# 从数据库查账号（比从日志提取更可靠）
ACCOUNT_A=$(mysql -u chat -p123456 chatroom -N -e "SELECT account FROM users WHERE nickname='Alice';" 2>/dev/null)
ACCOUNT_B=$(mysql -u chat -p123456 chatroom -N -e "SELECT account FROM users WHERE nickname='Bob';" 2>/dev/null)
USER_A=$(mysql -u chat -p123456 chatroom -N -e "SELECT id FROM users WHERE nickname='Alice';" 2>/dev/null)
USER_B=$(mysql -u chat -p123456 chatroom -N -e "SELECT id FROM users WHERE nickname='Bob';" 2>/dev/null)
[ -n "$ACCOUNT_A" ] && pass "  Alice账号=$ACCOUNT_A" || fail "  账号提取失败"

# ==================== 登录 ====================
echo "========== 登录 =========="

# 注意：客户端代码显示"登陆成功"（用户自定义文案），不是"登录成功"
run_client "1\n${ACCOUNT_A}\ntest123\n0\n0\n" /tmp/login_a.log
grep -qE "(登陆成功|登录成功|欢迎)" /tmp/login_a.log && pass "Alice 登录成功" || { fail "Alice 登录"; cat /tmp/login_a.log; }

STATUS_A=$(mysql -u chat -p123456 chatroom -N -e "SELECT status FROM users WHERE id=$USER_A;" 2>/dev/null)
[ "$STATUS_A" = "1" ] && pass "Alice 在线状态=1" || fail "Alice 状态=$STATUS_A"

# ==================== 私聊 ====================
echo "========== 私聊 =========="

run_client "1\n${ACCOUNT_A}\ntest123\n1\n${USER_B}\n私聊冒烟测试消息\n0\n0\n" /tmp/priv.log
sleep 2

MSG_N=$(mysql -u chat -p123456 chatroom -N -e "SELECT COUNT(*) FROM messages WHERE sender_id=$USER_A AND receiver_id=$USER_B AND content='私聊冒烟测试消息';" 2>/dev/null)
[ "$MSG_N" -gt 0 ] && pass "私聊入库" || fail "私聊未入库"

# Bob 登录收私聊（验证实时推送）
run_client "1\n${ACCOUNT_B}\ntest456\n0\n0\n" /tmp/bob_recv.log
sleep 2
grep -q "私聊冒烟测试消息" /tmp/bob_recv.log 2>/dev/null && pass "Bob 实时收到私聊" || fail "Bob 未收到私聊推送"

# ==================== 群组 ====================
echo "========== 群组 =========="

run_client "1\n${ACCOUNT_A}\ntest123\n4\n冒烟测试群\n0\n0\n" /tmp/group.log
sleep 2

GROUP_ID=$(mysql -u chat -p123456 chatroom -N -e "SELECT id FROM \`groups\` WHERE name='冒烟测试群';" 2>/dev/null)
[ -n "$GROUP_ID" ] && pass "建群 id=$GROUP_ID" || { fail "建群失败"; cat /tmp/group.log; }

run_client "1\n${ACCOUNT_B}\ntest456\n5\n${GROUP_ID}\n0\n0\n" /tmp/join.log
sleep 2
[ "$(mysql -u chat -p123456 chatroom -N -e "SELECT COUNT(*) FROM group_members WHERE group_id=$GROUP_ID AND user_id=$USER_B;" 2>/dev/null)" -gt 0 ] \
    && pass "Bob 加群" || fail "加群失败"

run_client "1\n${ACCOUNT_A}\ntest123\n2\n${GROUP_ID}\n群聊冒烟消息\n0\n0\n" /tmp/gchat.log
sleep 2
[ "$(mysql -u chat -p123456 chatroom -N -e "SELECT COUNT(*) FROM messages WHERE group_id=$GROUP_ID AND content='群聊冒烟消息';" 2>/dev/null)" -gt 0 ] \
    && pass "群聊入库" || fail "群聊失败"

# ==================== 历史 ====================
echo "========== 历史 =========="

run_client "1\n${ACCOUNT_A}\ntest123\n3\n0\n${USER_B}\n0\n0\n" /tmp/hist.log
sleep 2
grep -q "私聊冒烟测试消息" /tmp/hist.log && pass "私聊历史查询" || fail "历史查询失败"

# ==================== 验收数据 ====================
echo "========== 验收数据 =========="

SVR_RESIDUAL=$(mysql -u chat -p123456 chatroom -N -e "SELECT COUNT(*) FROM users WHERE nickname='测试用户1号';" 2>/dev/null)
[ "$SVR_RESIDUAL" = "0" ] && pass "验收测试数据已清理" || fail "残留${SVR_RESIDUAL}条验收数据"

# ==================== 清理 ====================
kill $SRV 2>/dev/null; wait $SRV 2>/dev/null
pkill chat_client 2>/dev/null || true

echo ""
echo "=========================================="
echo -e "  结果: ${GREEN}${PASS} 通过${NC}  ${RED}${FAIL} 失败${NC}"
echo "=========================================="
[ "$FAIL" -eq 0 ]
