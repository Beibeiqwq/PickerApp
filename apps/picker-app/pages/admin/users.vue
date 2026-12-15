<template>
  <UxShell title="用户管理" active-tab="profile" show-back>
    <view class="ux-content admin-users">
      <view class="users-toolbar">
        <text class="ux-section-title">用户列表</text>
        <view class="users-toolbar-actions">
          <button class="users-button" :loading="loading" :disabled="locked" @click="loadUsers()">刷新</button>
          <button class="users-button users-button-primary" :disabled="locked" @click="panelMode = 'create'">新增用户</button>
        </view>
      </view>

      <view class="users-card">
        <view class="users-search">
          <input
            v-model="searchKeyword"
            class="users-search-input"
            confirm-type="search"
            placeholder="查询账号、用户名称、手机号"
            @blur="searchKeyword = $event.detail.value"
            @confirm="search($event.detail.value)"
          />
          <button class="users-button" :disabled="locked" @click="search()">查询</button>
          <button class="users-button" :disabled="locked" @click="resetSearch">重置</button>
        </view>

        <text class="users-scroll-hint">左右滑动查看全部列</text>
        <scroll-view scroll-x class="users-table-scroll">
          <view class="users-table" role="table" aria-label="用户列表">
            <view class="users-row users-row-header" role="row">
              <text v-for="heading in headings" :key="heading" role="columnheader">{{ heading }}</text>
            </view>
            <view v-for="user in visibleUsers" :key="user.id" class="users-row" role="row">
              <view class="users-identity" role="cell">
                <image
                  v-if="user.avatar_url && !failedAvatars[user.id]"
                  :src="resolveUxImageUrl(user.avatar_url)"
                  class="users-avatar"
                  mode="aspectFill"
                  @error="failedAvatars[user.id] = true"
                />
                <text v-else class="users-avatar users-avatar-fallback" aria-hidden="true">
                  {{ adminUserName(user).slice(0, 1).toUpperCase() }}
                </text>
                <view class="users-identity-copy">
                  <text class="users-name">{{ adminUserName(user) }}</text>
                  <text v-if="user.username !== adminUserName(user)" class="users-account">{{ user.username }}</text>
                </view>
              </view>
              <text role="cell">{{ user.phone_masked || '—' }}</text>
              <text role="cell">{{ adminRole(user.role) }}</text>
              <text role="cell">{{ user.vehicle_count }}</text>
              <view class="users-pair" role="cell">
                <text class="users-online">{{ user.online_vehicle_count ?? '—' }}</text>
                <text aria-hidden="true"> / </text>
                <text class="users-offline">{{ user.offline_vehicle_count ?? '—' }}</text>
              </view>
              <view class="users-money" role="cell">
                <text class="users-balance">¥{{ adminMoney(user.balance_cents) }}</text>
                <text class="users-account">¥{{ adminMoney(user.total_recharge_cents) }}</text>
              </view>
              <text :class="{ 'users-overdue': user.overdue_cents > 0 }" role="cell">¥{{ adminMoney(user.overdue_cents) }}</text>
              <text role="cell">{{ adminTime(user.created_at) }}</text>
              <view class="users-row-actions" role="cell">
                <button class="users-link" :disabled="locked" @click="openPanel(user, 'view')">查看</button>
                <button class="users-link" :disabled="locked" @click="viewTransactions(user)">查看流水</button>
                <button class="users-link" :disabled="locked" @click="openPanel(user, 'edit')">编辑</button>
                <button
                  class="users-link users-link-danger"
                  :disabled="locked || user.id === currentUserId"
                  :loading="deletingUserId === user.id"
                  @click="confirmRemove(user)"
                >移除账号</button>
              </view>
            </view>
          </view>
        </scroll-view>

        <view v-if="loadFailed" class="users-state users-state-error" role="alert">用户列表加载失败，请刷新重试。</view>
        <view v-else-if="!users.length" class="users-state">
          {{ loading ? '正在加载用户…' : appliedKeyword ? '没有匹配的用户' : '暂无用户' }}
        </view>
        <view v-if="users.length" class="users-pagination">
          <text>共 {{ users.length }} 条 · 第 {{ page }} / {{ totalPages }} 页</text>
          <view v-if="totalPages > 1" class="users-toolbar-actions">
            <button class="users-button" :disabled="locked || page === 1" @click="page -= 1">上一页</button>
            <button class="users-button" :disabled="locked || page === totalPages" @click="page += 1">下一页</button>
          </view>
        </view>
      </view>
    </view>

    <template #overlay>
      <AdminUserPanel
        v-if="panelMode === 'create' || activeUser"
        :key="panelMode + activeUserId"
        :mode="panelMode"
        :user="activeUser"
        :refreshing="loading"
        @close="closePanel"
        @created="afterCreate"
        @changed="loadUsers()"
      />
    </template>
  </UxShell>
</template>

<script setup>
import { computed, onMounted, ref } from 'vue'
import AdminUserPanel from '../../components/uxbox/AdminUserPanel.vue'
import UxShell from '../../components/uxbox/UxShell.vue'
import { getUxRoute, resolveUxImageUrl } from '../../data/uxbox'
import { deleteUser, fetchAdminUsers } from '../../services/adminApi'
import { getCurrentUser } from '../../stores/session'
import { adminMoney, adminRole, adminTime, adminUserName } from '../../utils/adminDisplay'

const PAGE_SIZE = 20
const headings = [
  '用户名称 / 账号', '手机号', '角色', '绑定车辆数', '在线 / 离线', '余额 / 累计充值', '当前欠费', '创建时间', '操作'
]
const users = ref([])
const searchKeyword = ref('')
const appliedKeyword = ref('')
const page = ref(1)
const loading = ref(false)
const loadFailed = ref(false)
const deletingUserId = ref('')
const failedAvatars = ref({})
const panelMode = ref('')
const activeUserId = ref('')
const currentUserId = getCurrentUser()?.id
const locked = computed(() => loading.value || Boolean(deletingUserId.value))
const totalPages = computed(() => Math.max(1, Math.ceil(users.value.length / PAGE_SIZE)))
const visibleUsers = computed(() => users.value.slice((page.value - 1) * PAGE_SIZE, page.value * PAGE_SIZE))
const activeUser = computed(() => users.value.find((user) => user.id === activeUserId.value) || null)

onMounted(() => loadUsers())

async function loadUsers(keyword = appliedKeyword.value, resetPage = false) {
  if (loading.value) return
  loading.value = true
  loadFailed.value = false
  try {
    users.value = await fetchAdminUsers(keyword)
    appliedKeyword.value = keyword
    failedAvatars.value = {}
    page.value = resetPage ? 1 : Math.min(page.value, totalPages.value)
    if (activeUserId.value && !activeUser.value) closePanel()
  } catch (error) {
    loadFailed.value = true
    uni.showToast({ title: error.message || '加载失败', icon: 'none' })
  } finally {
    loading.value = false
  }
}

function search(keyword = searchKeyword.value) {
  if (!locked.value) loadUsers(keyword.trim(), true)
}

function resetSearch() {
  searchKeyword.value = ''
  search()
}

function openPanel(user, mode) {
  activeUserId.value = user.id
  panelMode.value = mode
}

function viewTransactions(user) {
  uni.navigateTo({ url: `${getUxRoute('admin_transactions')}?userId=${encodeURIComponent(user.id)}` })
}

function closePanel() {
  activeUserId.value = ''
  panelMode.value = ''
}

function afterCreate() {
  closePanel()
  loadUsers(appliedKeyword.value, true)
}

function confirmRemove(user) {
  if (user.id === currentUserId) return
  uni.showModal({
    title: '确认移除账号',
    content: `移除后账号 ${user.username} 将无法登录，并解除车辆绑定。`,
    confirmText: '移除',
    confirmColor: '#b42318',
    success: ({ confirm }) => {
      if (confirm) removeUser(user)
    }
  })
}

async function removeUser(user) {
  deletingUserId.value = user.id
  try {
    await deleteUser(user.id)
    users.value = users.value.filter((item) => item.id !== user.id)
    page.value = Math.min(page.value, totalPages.value)
    uni.showToast({ title: '账号已移除', icon: 'success' })
    await loadUsers()
  } catch (error) {
    uni.showToast({ title: error.message || '移除失败', icon: 'none' })
  } finally {
    deletingUserId.value = ''
  }
}
</script>

<style scoped>
.users-toolbar,
.users-toolbar-actions,
.users-search,
.users-pagination,
.users-row-actions,
.users-identity {
  display: flex;
  align-items: center;
  gap: 8px;
}

.users-toolbar,
.users-pagination {
  justify-content: space-between;
  flex-wrap: wrap;
}

.users-toolbar {
  margin-bottom: 14px;
}

.users-toolbar .ux-section-title {
  margin: 0;
}

.users-card {
  min-width: 0;
  overflow: hidden;
  border: 1px solid #e2e8f0;
  border-radius: 12px;
  background: #fff;
}

.users-search {
  padding: 14px;
}

.users-search-input {
  flex: 1;
  min-width: 0;
  max-width: 340px;
  height: 38px;
  padding: 0 10px;
  border: 1px solid #ccd7e3;
  border-radius: 8px;
  box-sizing: border-box;
  font-size: 13px;
}

.users-button {
  flex-shrink: 0;
  min-height: 38px;
  margin: 0;
  padding: 0 11px;
  border: 1px solid #d7e1ea;
  border-radius: 8px;
  background: #fff;
  color: #285468;
  font-size: 13px;
  font-weight: 600;
  line-height: 36px;
}

.users-button-primary {
  border-color: #096a74;
  background: #096a74;
  color: #fff;
}

.users-button::after,
.users-link::after {
  border: 0;
}

.users-scroll-hint {
  display: block;
  padding: 0 14px 10px;
  color: #58687b;
  font-size: 12px;
}

@media (min-width: 1450px) {
  .users-scroll-hint {
    display: none;
  }
}

.users-table-scroll {
  width: 100%;
}

.users-table {
  min-width: 1140px;
  border-top: 1px solid #e2e8f0;
}

.users-row {
  display: grid;
  grid-template-columns: minmax(155px, 1.3fr) minmax(102px, 0.85fr) 78px 78px 84px minmax(115px, 1fr) minmax(88px, 0.8fr) minmax(136px, 1fr) 212px;
  align-items: center;
  gap: 8px;
  min-height: 66px;
  padding: 8px 14px;
  border-bottom: 1px solid #edf1f5;
  box-sizing: border-box;
  color: #34445a;
  font-size: 13px;
  font-variant-numeric: tabular-nums;
}

.users-row-header {
  min-height: 44px;
  background: #f5f8fb;
  color: #44536a;
  font-weight: 700;
}

.users-identity,
.users-identity-copy,
.users-money {
  min-width: 0;
}

.users-avatar {
  flex: 0 0 32px;
  width: 32px;
  height: 32px;
  border-radius: 50%;
}

.users-avatar-fallback {
  background: #e6f3f5;
  color: #096a74;
  font-weight: 700;
  line-height: 32px;
  text-align: center;
}

.users-name,
.users-account,
.users-balance {
  display: block;
  overflow-wrap: anywhere;
}

.users-name {
  color: #172033;
  font-weight: 700;
}

.users-account {
  margin-top: 3px;
  color: #58687b;
  font-size: 12px;
}

.users-pair {
  white-space: nowrap;
}

.users-online {
  color: #087a67;
  font-weight: 650;
}

.users-offline,
.users-link-danger,
.users-state-error {
  color: #b42318;
}

.users-balance {
  color: #0b62a4;
  font-weight: 650;
}

.users-overdue {
  color: #b42318;
  font-weight: 650;
}

.users-row-actions {
  gap: 4px;
  white-space: nowrap;
}

.users-link {
  flex-shrink: 0;
  min-height: 36px;
  margin: 0;
  padding: 0 5px;
  border: 0;
  background: transparent;
  color: #096a74;
  font-size: 13px;
  line-height: 36px;
}

.users-link.users-link-danger {
  color: #b42318;
}

.users-button[disabled],
.users-link[disabled] {
  opacity: 0.55;
}

.users-pagination,
.users-state {
  min-height: 48px;
  padding: 10px 14px;
  box-sizing: border-box;
  color: #58687b;
  font-size: 13px;
}

.users-state.users-state-error {
  color: #b42318;
}
</style>
