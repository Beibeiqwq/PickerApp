import { defineConfig } from 'vite'
import uni from '@dcloudio/vite-plugin-uni'
import { LEGAL_UPDATED_ON, PRIVACY_UPDATED_ON, privacy, terms } from './data/legal'

function escapeHtml(value) {
  return value.replace(/[&<>"']/g, (character) => ({
    '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;', "'": '&#39;'
  })[character])
}

function renderLegalPage(title, updatedOn, sections) {
  const content = sections.map((section) => {
    const paragraphs = (section.paragraphs || []).map((text) => '<p>' + escapeHtml(text) + '</p>').join('')
    const entries = (section.entries || []).map((entry) =>
      '<h3>' + escapeHtml(entry.title) + '</h3><p>' + escapeHtml(entry.text) + '</p>' +
      (entry.url ? '<p><a rel="noreferrer" href="' + escapeHtml(entry.url) + '">第三方隐私说明</a></p>' : '')
    ).join('')
    return (section.important ? '<section class="important">' : '<section>') +
      '<h2>' + escapeHtml(section.title) + '</h2>' + paragraphs + entries + '</section>'
  }).join('\n')

  return '<!doctype html>\n<html lang="zh-CN"><head><meta charset="utf-8">' +
    '<meta name="viewport" content="width=device-width, initial-scale=1">' +
    '<meta name="referrer" content="no-referrer">' +
    '<meta http-equiv="Content-Security-Policy" content="default-src \'none\'; style-src \'unsafe-inline\'; base-uri \'none\'; form-action \'none\'">' +
    '<title>' + escapeHtml(title) + ' - 智捡管家</title>' +
    '<style>body{max-width:48rem;margin:2rem auto;padding:0 1rem;color:#172033;font:1rem/1.75 system-ui,sans-serif;overflow-wrap:anywhere}h2{font-size:1.25rem}h3{font-size:1.05rem}a{color:#096a74}.important{padding:0.25rem 1rem;border-left:0.25rem solid #096a74;background:#f0fdfa}</style>' +
    '</head><body><main><h1>' + escapeHtml(title) + '</h1><p>更新及生效日期 ' +
    escapeHtml(updatedOn) + '</p>\n' + content + '</main></body></html>\n'
}

export default defineConfig({
  plugins: [
    uni(),
    {
      name: 'picker-static-legal-pages',
      apply: 'build',
      generateBundle() {
        if (process.env.UNI_PLATFORM !== 'h5') return
        this.emitFile({
          type: 'asset',
          fileName: 'static/legal/terms.html',
          source: renderLegalPage('用户服务协议', LEGAL_UPDATED_ON, terms)
        })
        this.emitFile({
          type: 'asset',
          fileName: 'static/legal/privacy.html',
          source: renderLegalPage('隐私政策', PRIVACY_UPDATED_ON, privacy)
        })
      }
    }
  ]
})
