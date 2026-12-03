<template>
  <LegalDocument title="用户服务协议" :sections="terms" />
</template>

<script setup>
import LegalDocument from '../../components/uxbox/LegalDocument.vue'
import { terms } from '../../data/legal'
</script>
