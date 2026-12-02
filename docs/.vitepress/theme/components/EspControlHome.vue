<script setup lang="ts">
import { withBase } from 'vitepress'
import EspControlDemo from './EspControlDemo.vue'
import { homeFeedback, supportUrl } from './home-feedback'

const features = [
  {
    icon: '\u{F0335}',
    title: 'Control the whole room',
    description: 'Dim the lights, close the blinds, adjust the heating or start a Home Assistant scene with a tap.',
    link: '/card-types/',
    label: 'Explore card types',
  },
  {
    icon: '\u{F0595}',
    title: 'See what’s happening',
    description: 'Check the weather, room temperature, camera images and what’s playing on your speakers.',
    link: '/guides/',
    label: 'See practical examples',
  },
  {
    icon: '\u{F024B}',
    title: 'Make it yours',
    description: 'Arrange and resize cards, choose their colours and icons, and put extra controls on subpages.',
    link: '/features/setup',
    label: 'Explore the browser editor',
  },
]
</script>

<template>
  <main class="esp-home">
    <section class="home-hero home-wrap" aria-labelledby="home-title">
      <div class="hero-copy">
        <p class="eyebrow">A touchscreen for Home Assistant</p>
        <h1 id="home-title">Your smart home.<br><span>One touch away.</span></h1>
        <p class="hero-description">Turn a small ESP32 screen into a dedicated panel for the lights, heating, music and routines you use every day. Set it up in your browser, no YAML needed.</p>
        <div class="home-actions">
          <a class="home-button primary" :href="withBase('/screens/')">Choose a screen</a>
          <a class="home-button secondary" :href="withBase('/getting-started/install')">Install EspControl</a>
        </div>
        <p class="hero-detail">Connects to Home Assistant on your local network.</p>
      </div>
      <EspControlDemo />
    </section>

    <section class="home-section home-wrap" id="features" aria-labelledby="features-title">
      <h2 id="features-title">The controls you reach for every day</h2>
      <div class="feature-grid">
        <article v-for="feature in features" :key="feature.link" class="home-feature">
          <span class="feature-icon" aria-hidden="true">{{ feature.icon }}</span>
          <h3>{{ feature.title }}</h3>
          <p>{{ feature.description }}</p>
          <a :href="withBase(feature.link)">{{ feature.label }}</a>
        </article>
      </div>
    </section>

    <section class="home-section home-wrap setup-section" aria-labelledby="setup-title">
      <figure class="setup-photo">
        <img
          :src="withBase('/images/home_screen_hero.jpg')"
          alt="EspControl running on a compact ESP32 touchscreen with temperature, weather and lighting cards"
          width="1600" height="1288" loading="lazy" decoding="async"
        >
      </figure>
      <div class="setup-copy">
        <h2 id="setup-title">From bare screen to your own control panel</h2>
        <ol class="setup-steps">
          <li><a :href="withBase('/screens/')">Pick a supported ESP32 touchscreen.</a> Options range from compact 4-inch panels to 10.1-inch displays.</li>
          <li><a :href="withBase('/getting-started/install')">Install EspControl over USB.</a> Use Chrome or Edge, then connect the panel to your Wi-Fi.</li>
          <li><a :href="withBase('/getting-started/home-assistant-actions')">Connect to Home Assistant.</a> Enable actions and open the panel’s built-in editor to add your controls.</li>
        </ol>
      </div>
    </section>

    <section class="home-feedback" id="community" aria-labelledby="feedback-title">
      <div class="home-wrap feedback-inner">
        <div class="feedback-heading">
          <h2 id="feedback-title">What people say about EspControl</h2>
          <a :href="supportUrl">Read more on Buy Me a Coffee</a>
        </div>
        <div class="feedback-grid">
          <figure v-for="feedback in homeFeedback" :key="feedback.name + feedback.excerpt" class="feedback-card">
            <figcaption>
              <span class="feedback-avatar" aria-hidden="true">{{ feedback.name[0].toUpperCase() }}</span>
              <strong>{{ feedback.name }}</strong>
              <a :href="feedback.url" :aria-label="'Feedback from ' + feedback.name + ' on ' + feedback.source">{{ feedback.source }}</a>
            </figcaption>
            <blockquote><p>“{{ feedback.excerpt }}”</p></blockquote>
          </figure>
        </div>
      </div>
    </section>

    <footer class="home-wrap home-footer">
      <strong>EspControl</strong>
      <a :href="withBase('/reference/faq')">FAQ</a>
      <a :href="withBase('/getting-started/troubleshooting')">Troubleshooting</a>
      <a href="https://github.com/jtenniswood/espcontrol">GitHub</a>
      <a :href="supportUrl">Support the project</a>
    </footer>
  </main>
</template>

<style scoped src="./espcontrol-home.css"></style>
