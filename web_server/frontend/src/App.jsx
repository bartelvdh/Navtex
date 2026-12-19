import { useState } from 'react'
import NavConfig from './NavConfig.jsx'
import Navtex from './Navtex.jsx'
import './App.css'

function App() {
  const [activeTab, setActiveTab] = useState('messages')

  return (
    <main className="app-shell">
      <header className="app-header">
        <p className="eyebrow">NAVTEX RECEIVER</p>
        <h1 className="app-title">Receiver messages</h1>
      </header>

      <nav className="tabs" aria-label="Receiver views">
        <button
          type="button"
          className={activeTab === 'messages' ? 'tab active' : 'tab'}
          aria-current={activeTab === 'messages' ? 'page' : undefined}
          onClick={() => setActiveTab('messages')}
        >
          Messages
        </button>
        <button
          type="button"
          className={activeTab === 'configuration' ? 'tab active' : 'tab'}
          aria-current={activeTab === 'configuration' ? 'page' : undefined}
          onClick={() => setActiveTab('configuration')}
        >
          Configuration
        </button>
      </nav>

      <section className="view-panel">
        {activeTab === 'messages' ? <Navtex /> : <NavConfig />}
      </section>
    </main>
  )
}

export default App
