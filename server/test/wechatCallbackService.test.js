import test, { after } from 'node:test'
import assert from 'node:assert/strict'
import { pool } from '../src/db.js'
import {
  callbackItems,
  processWechatCallbackEvent
} from '../src/services/wechatCallbackService.js'

after(async () => {
  await pool.end()
})

test('popup accept event is audited and preserves at least one send allowance', async () => {
  const capture = callbackExecutor()
  const result = await processWechatCallbackEvent({
    FromUserName: 'openid-1',
    CreateTime: '1714037059',
    Event: 'subscribe_msg_popup_event',
    List: {
      TemplateId: 'template-1',
      SubscribeStatusString: 'accept'
    }
  }, capture.execute)

  assert.deepEqual(result, { handled: true, items: 1 })
  assert.equal(capture.calls.length, 3)
  assert.match(capture.calls[1].sql, /wechat_callback_events/)
  assert.match(capture.calls[2].sql, /GREATEST\(remaining_count, 1\)/)
  assert.deepEqual(capture.calls[2].params, ['user-1', 'template-1', 'accept', 1])
})

test('change reject event clears the recorded allowance', async () => {
  const capture = callbackExecutor()
  await processWechatCallbackEvent({
    FromUserName: 'openid-1',
    CreateTime: '1714037060',
    Event: 'subscribe_msg_change_event',
    List: [{ TemplateId: 'template-1', SubscribeStatusString: 'reject' }]
  }, capture.execute)

  assert.match(capture.calls[2].sql, /remaining_count = 0/)
})

test('duplicate callback event does not update subscription state twice', async () => {
  const capture = callbackExecutor({ duplicate: true })
  const result = await processWechatCallbackEvent({
    FromUserName: 'openid-1',
    CreateTime: '1714037061',
    Event: 'subscribe_msg_sent_event',
    List: {
      TemplateId: 'template-1',
      MsgID: 'message-1',
      ErrorCode: 0,
      ErrorStatus: 'success'
    }
  }, capture.execute)

  assert.deepEqual(result, { handled: true, items: 0 })
  assert.equal(capture.calls.length, 2)
})

test('callback list accepts both a single object and an array', () => {
  assert.equal(callbackItems({ List: { TemplateId: 'one' } }, 'subscribe_msg_popup_event').length, 1)
  assert.equal(callbackItems({ List: [{}, {}] }, 'subscribe_msg_popup_event').length, 2)
})

function callbackExecutor(options = {}) {
  const calls = []
  return {
    calls,
    execute: async (sql, params) => {
      calls.push({ sql, params })
      if (/SELECT id FROM users/.test(sql)) return [{ id: 'user-1' }]
      if (/INSERT IGNORE INTO wechat_callback_events/.test(sql)) {
        return { affectedRows: options.duplicate ? 0 : 1 }
      }
      return { affectedRows: 1 }
    }
  }
}
