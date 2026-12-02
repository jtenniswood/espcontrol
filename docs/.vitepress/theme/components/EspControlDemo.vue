<script setup lang="ts">
import { nextTick, ref } from 'vue'

const initialMessage = 'Try the lights, thermostat or Evening scene.'
const lightsOn = ref(true)
const blindsOpen = ref(true)
const playing = ref(false)
const temperature = ref(21)
const thermostatOpen = ref(false)
const message = ref(initialMessage)
const thermostatButton = ref<HTMLButtonElement>()
const backButton = ref<HTMLButtonElement>()

function toggleLights() {
  lightsOn.value = !lightsOn.value
  message.value = lightsOn.value ? 'Living room lights turned on.' : 'Living room lights turned off.'
}

function toggleBlinds() {
  blindsOpen.value = !blindsOpen.value
  message.value = blindsOpen.value ? 'Living room blinds opened.' : 'Living room blinds closed.'
}

function toggleMusic() {
  playing.value = !playing.value
  message.value = playing.value ? 'Kitchen speaker playing.' : 'Kitchen speaker paused.'
}

async function showThermostat(open: boolean) {
  thermostatOpen.value = open
  message.value = open ? 'Adjust the thermostat with the plus and minus buttons.' : 'Back to the room controls.'
  await nextTick()
  const focusTarget = open ? backButton.value : thermostatButton.value
  focusTarget?.focus()
}

function adjustTemperature(step: number) {
  temperature.value += step
  message.value = `Thermostat set to ${temperature.value}°C.`
}

function runEvening() {
  lightsOn.value = false
  blindsOpen.value = false
  playing.value = false
  message.value = 'Evening scene activated. Lights off, blinds closed, music paused.'
}

function reset() {
  lightsOn.value = true
  blindsOpen.value = true
  playing.value = false
  temperature.value = 21
  thermostatOpen.value = false
  message.value = 'Demo reset. ' + initialMessage
}
</script>

<template>
  <section class="demo-stage" id="demo" aria-labelledby="demo-title">
    <div class="demo-header">
      <h2 id="demo-title"><span aria-hidden="true" class="demo-status"></span> Interactive demo</h2>
      <button type="button" class="demo-reset" @click="reset">Reset demo</button>
    </div>

    <div class="device-bezel">
      <div class="device-screen">
        <div class="device-statusbar" aria-hidden="true">
          <span>Living room</span>
          <span>18:42</span>
          <span class="demo-icon">&#xF0928;</span>
        </div>

        <div v-if="!thermostatOpen" class="device-grid">
          <button type="button" class="device-card lights" aria-label="Living room lights" :aria-pressed="lightsOn" @click="toggleLights">
            <span class="demo-icon" aria-hidden="true">&#xF0335;</span>
            <span>Lights <small>{{ lightsOn ? 'On' : 'Off' }}</small></span>
          </button>
          <button ref="thermostatButton" type="button" class="device-card thermostat" :aria-label="`Thermostat, target ${temperature} degrees Celsius`" @click="showThermostat(true)">
            <span class="card-reading">{{ temperature }}<small>°C</small></span>
            <span>Heating <small>Target</small></span>
          </button>
          <div class="device-card weather">
            <span class="demo-icon" aria-hidden="true">&#xF0595;</span>
            <span>Outside <small>14°C</small></span>
          </div>
          <button type="button" class="device-card blinds" aria-label="Living room blinds" :aria-pressed="blindsOpen" @click="toggleBlinds">
            <span class="demo-icon" aria-hidden="true">&#xF00AC;</span>
            <span>Blinds <small>{{ blindsOpen ? 'Open' : 'Closed' }}</small></span>
          </button>
          <button type="button" class="device-card music" aria-label="Kitchen speaker" :aria-pressed="playing" @click="toggleMusic">
            <span class="demo-icon" aria-hidden="true">&#xF075A;</span>
            <span>Music <small>{{ playing ? 'Playing' : 'Paused' }}</small></span>
          </button>
          <button type="button" class="device-card evening" @click="runEvening">
            <span class="demo-icon" aria-hidden="true">&#xF1A4C;</span>
            <span>Evening <small>Scene</small></span>
          </button>
        </div>

        <div v-else class="thermostat-panel" @keydown.esc="showThermostat(false)">
          <button ref="backButton" type="button" class="demo-back" @click="showThermostat(false)">
            <span class="demo-icon" aria-hidden="true">&#xF0141;</span> Back
          </button>
          <div class="temperature-controls">
            <button type="button" aria-label="Lower temperature" :disabled="temperature <= 16" @click="adjustTemperature(-1)">−</button>
            <p><strong>{{ temperature }}°C</strong><span>Target temperature</span></p>
            <button type="button" aria-label="Raise temperature" :disabled="temperature >= 28" @click="adjustTemperature(1)">+</button>
          </div>
        </div>
      </div>
    </div>

    <div class="demo-footer">
      <p role="status">{{ message }}</p>
      <span>Simulated home</span>
    </div>
  </section>
</template>

<style scoped src="./espcontrol-demo.css"></style>
