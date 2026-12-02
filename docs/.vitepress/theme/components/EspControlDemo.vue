<script setup lang="ts">
import { withBase } from 'vitepress'
import { ref } from 'vue'

const offPhoto = withBase('/images/homepage-panel-off.webp')
const activePhoto = withBase('/images/homepage-panel-active.webp')

// Bounds and corners are percentages projected from the editor capture onto the cropped photo.
const hotspots = [
  { name: 'Lights', bounds: [56.3746, 24.888, 25.152, 24.1886], corners: '15.6287% 0%, 100% 17.1793%, 81.5537% 100%, 0% 80.0022%' },
  { name: 'Blinds', bounds: [52.3716, 45.597, 24.1904, 23.8376], corners: '15.4082% 0%, 100% 20.4863%, 81.8535% 100%, 0% 76.9745%' },
  { name: 'Music', bounds: [29.6696, 59.7815, 21.1758, 22.4859], corners: '13.9893% 0%, 100% 22.674%, 83.469% 100%, 0% 75.0733%' },
  { name: 'Evening', bounds: [48.5709, 65.2339, 23.2935, 23.4899], corners: '15.1933% 0%, 100% 23.5414%, 82.1432% 100%, 0% 74.1693%' },
] as const

type Hotspot = typeof hotspots[number]
type Toggle = Exclude<Hotspot['name'], 'Evening'>

const initialState = { Lights: true, Blinds: true, Music: false }
const state = ref({ ...initialState })
const hint = 'Try Lights, Blinds, Music or Evening on the screen.'
const message = ref(hint)

const responses: Record<Toggle, [off: string, on: string]> = {
  Lights: ['Lights off.', 'Lights on.'],
  Blinds: ['Blinds closed.', 'Blinds open.'],
  Music: ['Music paused.', 'Music playing.'],
}

function press(name: Hotspot['name']) {
  if (name === 'Evening') {
    state.value = { Lights: false, Blinds: false, Music: false }
    message.value = 'Evening scene. Lights off, blinds closed, music paused.'
    return
  }

  state.value[name] = !state.value[name]
  message.value = responses[name][state.value[name] ? 1 : 0]
}

function reset() {
  state.value = { ...initialState }
  message.value = hint
}

function hotspotStyle({ bounds: [left, top, width, height], corners }: Hotspot) {
  return {
    left: left + '%',
    top: top + '%',
    width: width + '%',
    height: height + '%',
    clipPath: 'polygon(' + corners + ')',
    // Align the active-state photo with the underlying photo inside this card.
    backgroundSize: (10000 / width) + '% ' + (10000 / height) + '%',
    backgroundPosition: (100 * left / (100 - width)) + '% ' + (100 * top / (100 - height)) + '%',
  }
}
</script>

<template>
  <figure id="demo" class="device-demo" aria-label="Interactive EspControl demo">
    <div class="device-photo" :style="{ '--active-photo': 'url(' + activePhoto + ')' }">
      <img
        :src="offPhoto" width="1156" height="1122" fetchpriority="high"
        alt="A 4-inch P4-86 panel showing EspControl’s 3-by-3 grid, with room temperature and a weather forecast"
      >
      <button
        v-for="hotspot in hotspots" :key="hotspot.name" type="button" class="device-hotspot"
        :style="hotspotStyle(hotspot)" :aria-label="hotspot.name === 'Evening' ? 'Evening scene' : hotspot.name"
        :aria-pressed="hotspot.name === 'Evening' ? undefined : state[hotspot.name]"
        @click="press(hotspot.name)"
      ></button>
    </div>
    <figcaption class="device-caption">
      <p role="status">{{ message }}</p>
      <button type="button" class="demo-reset" @click="reset">Reset demo</button>
    </figcaption>
  </figure>
</template>

<style scoped>
.device-demo {
  min-width: 0;
  scroll-margin-top: 5rem;
}

.device-photo {
  position: relative;
  background: #20232a;
}

.device-photo img {
  display: block;
  width: 100%;
  height: auto;
}

.device-hotspot {
  position: absolute;
  background-repeat: no-repeat;
  forced-color-adjust: none;
}

.device-hotspot[aria-pressed='true'] {
  background-image: var(--active-photo);
}

.device-hotspot::after {
  position: absolute;
  inset: 0;
  content: '';
  background: transparent;
}

.device-hotspot:hover::after {
  background: #fff2;
}

.device-hotspot:focus-visible::after {
  background: #fff6;
}

.device-caption {
  display: flex;
  justify-content: space-between;
  align-items: baseline;
  gap: 0.75rem;
  min-height: 3.25rem;
  margin-top: 0.45rem;
  color: var(--vp-c-text-2);
  font-size: 0.875rem;
  line-height: 1.5;
}

.demo-reset {
  min-height: 2.75rem;
  text-decoration: underline;
  text-underline-offset: 0.2em;
  white-space: nowrap;
}

.demo-reset:hover {
  color: var(--vp-c-text-1);
}
</style>
