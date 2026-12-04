<template>
  <LegalDocument title="隐私政策" :sections="privacy" :updated-on="PRIVACY_UPDATED_ON" />
</template>

<script setup>
import LegalDocument from '../../components/uxbox/LegalDocument.vue'
import { privacy, PRIVACY_UPDATED_ON } from '../../data/legal'
</script>
