interface HomeFeedback {
  name: string
  excerpt: string
  source: string
  url: string
}

export const supportUrl = 'https://buymeacoffee.com/jtenniswood'

export const homeFeedback: HomeFeedback[] = [
  {
    name: 'maddie',
    excerpt: 'Great balance of power and simplicity.',
    source: 'Buy Me a Coffee',
    url: supportUrl,
  },
  {
    name: 'Taylor',
    excerpt: '… easier for my family to control everything …',
    source: 'Buy Me a Coffee',
    url: supportUrl,
  },
  {
    name: 'Dave W',
    excerpt: '… a simple controller for my Sonos …',
    source: 'Buy Me a Coffee',
    url: supportUrl,
  },
  {
    name: 'Corza - github',
    excerpt: '… now running a permanent wall display!',
    source: 'Buy Me a Coffee',
    url: supportUrl,
  },
]
