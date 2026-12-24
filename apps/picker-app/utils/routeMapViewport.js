import { FIT_ROUTE_CAMERA, moveMapCamera } from './routeMap.js'

export function mountRouteMapViewport(surface, draw) {
  const canvas = document.createElement('canvas')
  canvas.setAttribute('aria-label', '车辆路网地图')
  canvas.style.width = '100%'
  canvas.style.height = '100%'
  canvas.style.display = 'block'
  surface.append(canvas)
  const context = canvas.getContext('2d')
  const pointers = new Map()
  let camera = FIT_ROUTE_CAMERA
  let frame = 0

  function render() {
    frame = 0
    const { width, height } = canvas.getBoundingClientRect()
    if (!width || !height) return
    const dpr = Math.min(2, window.devicePixelRatio || 1)
    const bitmapWidth = Math.round(width * dpr)
    const bitmapHeight = Math.round(height * dpr)
    if (canvas.width !== bitmapWidth) canvas.width = bitmapWidth
    if (canvas.height !== bitmapHeight) canvas.height = bitmapHeight
    context.setTransform(bitmapWidth / width, 0, 0, bitmapHeight / height, 0, 0)
    draw({ canvas: context, viewport: { width, height }, camera })
  }

  function scheduleDraw() {
    if (!frame) frame = requestAnimationFrame(render)
  }

  function move(rect, gesture) {
    camera = moveMapCamera(camera, rect, gesture)
    scheduleDraw()
  }

  function zoom(factor, event) {
    const rect = canvas.getBoundingClientRect()
    const anchor = event ? pointerPoint(event, rect) : { x: rect.width / 2, y: rect.height / 2 }
    move(rect, { from: anchor, to: anchor, factor })
  }

  function fit() {
    camera = FIT_ROUTE_CAMERA
    scheduleDraw()
  }

  function start(event) {
    if (event.button !== 0 || pointers.size >= 2) return
    canvas.setPointerCapture(event.pointerId)
    pointers.set(event.pointerId, pointerPoint(event, canvas.getBoundingClientRect()))
  }

  function drag(event) {
    if (!pointers.has(event.pointerId)) return
    const rect = canvas.getBoundingClientRect()
    const before = gestureCenter(pointers.values())
    pointers.set(event.pointerId, pointerPoint(event, rect))
    const after = gestureCenter(pointers.values())
    move(rect, { from: before, to: after, factor: after.distance / before.distance })
  }

  function end(event) {
    pointers.delete(event.pointerId)
  }

  canvas.addEventListener('pointerdown', start)
  canvas.addEventListener('pointermove', drag)
  canvas.addEventListener('pointerup', end)
  canvas.addEventListener('pointercancel', end)
  canvas.addEventListener('lostpointercapture', end)
  canvas.addEventListener('wheel', (event) => {
    event.preventDefault()
    if (!event.deltaY) return
    const unit = event.deltaMode === 1 ? 16 : event.deltaMode === 2 ? canvas.clientHeight : 1
    zoom(Math.exp(-0.002 * event.deltaY * unit), event)
  }, { passive: false })
  const resize = new ResizeObserver(scheduleDraw)
  resize.observe(canvas)

  return {
    fit, zoom, scheduleDraw,
    dispose() {
      resize.disconnect()
      cancelAnimationFrame(frame)
      canvas.remove()
    }
  }
}

function pointerPoint(event, rect) {
  return { x: event.clientX - rect.left, y: event.clientY - rect.top }
}

function gestureCenter(points) {
  const [first, second] = points
  if (!second) return { ...first, distance: 1 }
  return {
    x: (first.x + second.x) / 2,
    y: (first.y + second.y) / 2,
    distance: Math.max(1, Math.hypot(first.x - second.x, first.y - second.y))
  }
}
