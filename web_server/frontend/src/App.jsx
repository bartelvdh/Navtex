import { useState } from 'react'
import NavConfig from './NavConfig.jsx'
import Navtex from './Navtex.jsx'
import './App.css'

function App() {
  const [activeTab, setActiveTab] = useState('messages')

  return (
    <main className="app-shell">
      <div className="topbar">
        <header className="app-header">
          <p className="eyebrow">NAVTEX RECEIVER</p>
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
      </div>

      <section className="view-panel">
        {activeTab === 'messages' ? <Navtex /> : <NavConfig />}
      </section>
    </main>
  )
}

export default App
