<template>
  <LegalDocument title="隐私政策" :sections="privacy" />
</template>

<script setup>
import LegalDocument from '../../components/uxbox/LegalDocument.vue'
import { privacy } from '../../data/legal'
</script>
