import './App.css'

function App() {
  return (
    <main className="app-shell">
      <header className="site-header">
        <a className="brand" href="/" aria-label="NAVTEX home">
          <span className="brand-mark" aria-hidden="true">N</span>
          <span>NAVTEX</span>
        </a>
        <span className="header-label">RECEIVER INTERFACE</span>
      </header>

      <section className="welcome" aria-labelledby="welcome-title">
        <p className="eyebrow">WELCOME ABOARD</p>
        <h1 id="welcome-title">Your messages,<br />all in one place.</h1>
        <p className="intro">
          The React app is ready. This is a starting point for the NAVTEX
          receiver interface.
        </p>
        <div className="api-card">
          <span className="api-indicator" aria-hidden="true" />
          <div>
            <p className="api-label">MESSAGE API</p>
            <code>GET /messagelist</code>
          </div>
          <span className="api-note">Ready to connect</span>
        </div>
      </section>

      <footer className="site-footer">
        <span>NAVTEX RECEIVER</span>
        <span>React · Vite</span>
      </footer>
    </main>
  )
}

export default App
