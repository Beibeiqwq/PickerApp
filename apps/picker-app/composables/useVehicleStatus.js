import { onHide, onShow, onUnload } from '@dcloudio/uni-app'
import { onUnmounted, ref } from 'vue'
import { getUxRoute } from '../data/uxbox'
import { connectStatusStream, createEmptyStatus, getStatusSnapshot } from '../services/statusApi'

export function useVehicleStatus(vehicleId) {
  const status = ref(createEmptyStatus())
  const hasStatus = ref(false)
  const streamConnected = ref(false)
  let session = null

  onShow(() => {
    if (!vehicleId.value || session) return
    const currentId = vehicleId.value
    const current = { stream: null, received: false }
    session = current
    const revoke = ({ message }) => {
      if (session !== current) return
      stop()
      hasStatus.value = false
      status.value = createEmptyStatus()
      uni.showModal({
        title: '无法查看车辆状态',
        content: message || '当前账号已失去车辆访问权限。',
        showCancel: false,
        success: ({ confirm }) => {
          if (confirm) uni.reLaunch({ url: getUxRoute('picker_robot_list') })
        }
      })
    }

    current.stream = connectStatusStream(currentId, {
      onOpen: () => { streamConnected.value = true },
      onClose: () => { streamConnected.value = false },
      onError: () => { streamConnected.value = false },
      onMessage: (data) => {
        current.received = true
        hasStatus.value = true
        status.value = data
      },
      onRevoked: revoke
    })

    getStatusSnapshot(currentId).then((snapshot) => {
      if (session === current && !current.received) {
        hasStatus.value = true
        status.value = snapshot
      }
    }).catch((error) => {
      if (session !== current) return
      if (error.statusCode === 403) {
        revoke(error)
      } else if (!current.received) {
        uni.showToast({ title: error.message || '状态加载失败', icon: 'none' })
      }
    })
  })

  function stop() {
    session?.stream?.close()
    session = null
    streamConnected.value = false
  }
  onHide(stop)
  onUnload(stop)
  onUnmounted(stop)

  return { status, hasStatus, streamConnected }
}
