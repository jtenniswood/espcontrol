<script setup lang="ts">
import { withBase } from 'vitepress'
import EspControlDemo from './EspControlDemo.vue'
import { homeFeedback, supportUrl } from './home-feedback'

const features = [
  {
    title: 'Control a room',
    description: 'Switch lights, move blinds, adjust the thermostat or run a Home Assistant scene from a single screen.',
    link: '/card-types/',
    label: 'Browse the controls',
  },
  {
    title: 'Check your home at a glance',
    description: 'Put temperatures, door and window sensors, weather forecasts and camera images where you can see them.',
    link: '/guides/',
    label: 'See example setups',
  },
  {
    title: 'Build your own layout',
    description: 'Drag and resize cards, choose icons and colours, and group your controls into pages for different rooms.',
    link: '/features/setup',
    label: 'Explore the layout editor',
  },
]
</script>

<template>
  <main class="esp-home">
    <section class="home-hero home-wrap" aria-labelledby="home-title">
      <div class="hero-copy">
        <h1 id="home-title">A touchscreen for Home Assistant</h1>
        <p class="hero-description">Put the controls you use every day on a small, dedicated screen. EspControl runs on supported ESP32 panels and connects to Home Assistant over your local network. Set it up in a browser, no YAML needed.</p>
        <div class="home-actions">
          <a class="home-button" :href="withBase('/screens/')">Choose a screen</a>
          <a class="text-link" :href="withBase('/getting-started/install')">Installation guide</a>
        </div>
      </div>
      <EspControlDemo />
    </section>

    <section class="home-section home-wrap" id="features" aria-labelledby="features-title">
      <h2 id="features-title">What you can do with EspControl</h2>
      <div class="feature-grid">
        <article v-for="feature in features" :key="feature.link" class="home-feature">
          <h3>{{ feature.title }}</h3>
          <p>{{ feature.description }}</p>
          <a class="text-link" :href="withBase(feature.link)">{{ feature.label }}</a>
        </article>
      </div>
    </section>

    <section class="home-section home-wrap setup-section" aria-labelledby="setup-title">
      <h2 id="setup-title">Get started</h2>
      <ol class="setup-steps">
        <li><a class="text-link" :href="withBase('/screens/')">Pick a supported touchscreen.</a> Choose from 4-inch to 10.1-inch panels.</li>
        <li><a class="text-link" :href="withBase('/getting-started/install')">Install EspControl over USB.</a> Use Chrome or Edge, then connect the panel to Wi-Fi.</li>
        <li><a class="text-link" :href="withBase('/getting-started/home-assistant-actions')">Connect to Home Assistant.</a> Enable actions and open the panel’s web editor to add your controls.</li>
      </ol>
    </section>

    <section class="home-section home-wrap" id="community" aria-labelledby="feedback-title">
      <div class="feedback-heading">
        <h2 id="feedback-title">What people say about EspControl</h2>
        <a class="text-link" :href="supportUrl">More on Buy Me a Coffee</a>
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
