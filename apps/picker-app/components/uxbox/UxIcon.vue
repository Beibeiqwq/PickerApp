<template>
  <view class="ux-icon" :style="iconStyle"></view>
</template>

<script setup>
import { computed } from 'vue'

const props = defineProps({
  name: {
    type: String,
    default: 'info'
  },
  size: {
    type: [Number, String],
    default: 36
  }
})

const aliases = {
  home: 'house',
  pin: 'map-pin',
  location: 'map-pin',
  note: 'file-text',
  alert: 'circle-alert',
  message: 'message-circle',
  weight: 'scale',
  card: 'credit-card',
  logout: 'log-out'
}

const icons = {
  menu: [
    '<path d="M4 6h16M4 12h16M4 18h16"/>'
  ],
  close: [
    '<path d="m6 6 12 12M18 6 6 18"/>'
  ],
  house: [
    '<path d="M15 21v-8a1 1 0 0 0-1-1h-4a1 1 0 0 0-1 1v8"/>',
    '<path d="M3 10a2 2 0 0 1 .7-1.5l7-6a2 2 0 0 1 2.6 0l7 6A2 2 0 0 1 21 10v9a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z"/>'
  ],
  bot: [
    '<path d="M12 8V4H8"/>',
    '<rect width="16" height="12" x="4" y="8" rx="2"/>',
    '<path d="M2 14h2"/>',
    '<path d="M20 14h2"/>',
    '<path d="M15 13v2"/>',
    '<path d="M9 13v2"/>'
  ],
  car: [
    '<path d="M5 17h14l-1-7H6zM7 10l1.5-4h7L17 10M7 17v2M17 17v2"/>',
    '<circle cx="8" cy="14" r="1"/>',
    '<circle cx="16" cy="14" r="1"/>'
  ],
  battery: [
    '<rect width="16" height="10" x="2" y="7" rx="2"/>',
    '<path d="M22 11v2"/>',
    '<path d="M6 11v2"/>',
    '<path d="M10 11v2"/>',
    '<path d="M14 11v2"/>'
  ],
  'map-pin': [
    '<path d="M20 10c0 5-5.5 10.2-7.4 11.8a1 1 0 0 1-1.2 0C9.5 20.2 4 15 4 10a8 8 0 0 1 16 0"/>',
    '<circle cx="12" cy="10" r="3"/>'
  ],
  hash: [
    '<path d="M4 9h16"/>',
    '<path d="M4 15h16"/>',
    '<path d="M10 3 8 21"/>',
    '<path d="m16 3-2 18"/>'
  ],
  'file-text': [
    '<path d="M15 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V7z"/>',
    '<path d="M14 2v4a2 2 0 0 0 2 2h4"/>',
    '<path d="M10 9H8"/>',
    '<path d="M16 13H8"/>',
    '<path d="M16 17H8"/>'
  ],
  image: [
    '<rect width="18" height="18" x="3" y="3" rx="2"/>',
    '<circle cx="9" cy="9" r="2"/>',
    '<path d="m21 15-3.1-3.1a2 2 0 0 0-2.8 0L6 21"/>'
  ],
  plus: [
    '<path d="M5 12h14"/>',
    '<path d="M12 5v14"/>'
  ],
  edit: [
    '<path d="M12 20h9"/>',
    '<path d="M16.5 3.5a2.1 2.1 0 0 1 3 3L7 19l-4 1 1-4z"/>'
  ],
  'chevron-right': [
    '<path d="m9 18 6-6-6-6"/>'
  ],
  'chevron-left': [
    '<path d="m15 18-6-6 6-6"/>'
  ],
  'circle-alert': [
    '<circle cx="12" cy="12" r="10"/>',
    '<path d="M12 8v4"/>',
    '<path d="M12 16h.01"/>'
  ],
  info: [
    '<circle cx="12" cy="12" r="10"/>',
    '<path d="M12 16v-4"/>',
    '<path d="M12 8h.01"/>'
  ],
  'message-circle': [
    '<path d="M7.9 20A9 9 0 1 0 4 16.1L2 22z"/>'
  ],
  user: [
    '<path d="M19 21v-2a4 4 0 0 0-4-4H9a4 4 0 0 0-4 4v2"/>',
    '<circle cx="12" cy="7" r="4"/>'
  ],
  list: [
    '<path d="M8 6h13"/>',
    '<path d="M8 12h13"/>',
    '<path d="M8 18h13"/>',
    '<path d="M3 6h.01"/>',
    '<path d="M3 12h.01"/>',
    '<path d="M3 18h.01"/>'
  ],
  search: [
    '<circle cx="11" cy="11" r="8"/>',
    '<path d="m21 21-4.3-4.3"/>'
  ],
  activity: [
    '<path d="M22 12h-4l-3 9L9 3l-3 9H2"/>'
  ],
  zap: [
    '<path d="M4 14a1 1 0 0 1-.8-1.6l9.9-10.2a.5.5 0 0 1 .9.4L12.3 10H20a1 1 0 0 1 .8 1.6L10.9 21.8a.5.5 0 0 1-.9-.4l1.7-7.4z"/>'
  ],
  egg: [
    '<path d="M12 22c4 0 7-3 7-7.5C19 9 15.5 2 12 2S5 9 5 14.5C5 19 8 22 12 22z"/>'
  ],
  scale: [
    '<path d="m16 16 3-8 3 8c-.9.7-1.9 1-3 1s-2.1-.3-3-1"/>',
    '<path d="m2 16 3-8 3 8c-.9.7-1.9 1-3 1s-2.1-.3-3-1"/>',
    '<path d="M7 21h10"/>',
    '<path d="M12 3v18"/>',
    '<path d="M3 7h2c2 0 5-1 7-2 2 1 5 2 7 2h2"/>'
  ],
  package: [
    '<path d="m7.5 4.3 9 5.2"/>',
    '<path d="M21 8a2 2 0 0 0-1-1.7l-7-4a2 2 0 0 0-2 0l-7 4A2 2 0 0 0 3 8v8a2 2 0 0 0 1 1.7l7 4a2 2 0 0 0 2 0l7-4a2 2 0 0 0 1-1.7z"/>',
    '<path d="m3.3 7 8.7 5 8.7-5"/>',
    '<path d="M12 22V12"/>'
  ],
  refresh: [
    '<path d="M20 11a8 8 0 0 0-14.7-4L3 9"/>',
    '<path d="M3 4v5h5"/>',
    '<path d="M4 13a8 8 0 0 0 14.7 4L21 15"/>',
    '<path d="M21 20v-5h-5"/>'
  ],
  truck: [
    '<path d="M10 17h4V5H2v12h3"/>',
    '<path d="M14 9h4l4 4v4h-3"/>',
    '<circle cx="7.5" cy="17.5" r="2.5"/>',
    '<circle cx="16.5" cy="17.5" r="2.5"/>'
  ],
  trash: [
    '<path d="M3 6h18"/>',
    '<path d="M8 6V4h8v2"/>',
    '<path d="M19 6l-1 15H6L5 6"/>',
    '<path d="M10 11v6"/>',
    '<path d="M14 11v6"/>'
  ],
  bell: [
    '<path d="M10.3 21a2 2 0 0 0 3.4 0"/>',
    '<path d="M18 8A6 6 0 0 0 6 8c0 7-3 7-3 9h18c0-2-3-2-3-9"/>'
  ],
  wallet: [
    '<path d="M19 7V5a2 2 0 0 0-2-2H5a2 2 0 0 0 0 4h15a1 1 0 0 1 1 1v4h-3a2 2 0 0 0 0 4h3v3a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V5"/>',
    '<path d="M18 12h.01"/>'
  ],
  'credit-card': [
    '<rect width="20" height="14" x="2" y="5" rx="2"/>',
    '<path d="M2 10h20"/>'
  ],
  clock: [
    '<circle cx="12" cy="12" r="10"/>',
    '<path d="M12 6v6l4 2"/>'
  ],
  calendar: [
    '<path d="M8 2v4"/>',
    '<path d="M16 2v4"/>',
    '<rect width="18" height="18" x="3" y="4" rx="2"/>',
    '<path d="M3 10h18"/>'
  ],
  settings: [
    '<path d="M12.2 2h-.4a2 2 0 0 0-2 2v.2a2 2 0 0 1-1 1.7l-.4.2a2 2 0 0 1-2 0l-.2-.1a2 2 0 0 0-2.7.7l-.2.4a2 2 0 0 0 .7 2.7l.2.1a2 2 0 0 1 1 1.7v.5a2 2 0 0 1-1 1.7l-.2.1a2 2 0 0 0-.7 2.7l.2.4a2 2 0 0 0 2.7.7l.2-.1a2 2 0 0 1 2 0l.4.2a2 2 0 0 1 1 1.7v.2a2 2 0 0 0 2 2h.4a2 2 0 0 0 2-2v-.2a2 2 0 0 1 1-1.7l.4-.2a2 2 0 0 1 2 0l.2.1a2 2 0 0 0 2.7-.7l.2-.4a2 2 0 0 0-.7-2.7l-.2-.1a2 2 0 0 1-1-1.7v-.5a2 2 0 0 1 1-1.7l.2-.1a2 2 0 0 0 .7-2.7l-.2-.4a2 2 0 0 0-2.7-.7l-.2.1a2 2 0 0 1-2 0l-.4-.2a2 2 0 0 1-1-1.7V4a2 2 0 0 0-2-2z"/>',
    '<circle cx="12" cy="12" r="3"/>'
  ],
  check: [
    '<path d="M20 6 9 17l-5-5"/>'
  ],
  'log-out': [
    '<path d="M9 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h4"/>',
    '<path d="M16 17l5-5-5-5"/>',
    '<path d="M21 12H9"/>'
  ]
}

const iconKey = computed(() => {
  const name = String(props.name || '').trim()
  return aliases[name] || name || 'info'
})

const iconUrl = computed(() => {
  const paths = icons[iconKey.value] || icons.info
  const svg = `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="black" stroke-width="2.1" stroke-linecap="round" stroke-linejoin="round">${paths.join('')}</svg>`
  return `data:image/svg+xml,${encodeURIComponent(svg)}`
})

const iconStyle = computed(() => {
  const value = Number(props.size) || 36
  // #ifdef MP-WEIXIN
  const maskImage = `url(${iconUrl.value})`
  return {
    width: `${value}rpx`,
    height: `${value}rpx`,
    backgroundColor: 'currentColor',
    '-webkit-mask-image': maskImage,
    '-webkit-mask-size': 'contain',
    '-webkit-mask-position': 'center',
    '-webkit-mask-repeat': 'no-repeat',
    maskImage,
    maskSize: 'contain',
    maskPosition: 'center',
    maskRepeat: 'no-repeat'
  }
  // #endif
  // #ifndef MP-WEIXIN
  const mask = `url("${iconUrl.value}") center / contain no-repeat`
  return {
    width: `${value}rpx`,
    height: `${value}rpx`,
    backgroundColor: 'currentColor',
    WebkitMask: mask,
    mask
  }
  // #endif
})
</script>

<style>
.ux-icon {
  display: inline-flex;
  flex-shrink: 0;
  color: currentColor;
}
</style>
