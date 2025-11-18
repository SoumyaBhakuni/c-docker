import React from 'react';
import { Link } from 'react-router-dom';
// NO CSS IMPORT NEEDED!

function Home() {
  return (
    <div className="text-center">
      {/* Hero Section */}
      <header className="bg-gradient-to-br from-slate-800 to-cyan-700 text-white py-24 px-4">
        <h1 className="text-5xl font-bold mb-4">
          Build. Ship. Run. <span className="text-yellow-400">From Scratch.</span>
        </h1>
        <p className="text-xl mb-10 text-gray-100 max-w-2xl mx-auto">
          A full-stack container platform engineered with C, Node.js, and React.
        </p>
        <Link 
          to="/dashboard" 
          className="bg-yellow-400 text-slate-900 px-8 py-3 rounded-lg font-bold text-lg hover:bg-yellow-300 transition-colors shadow-lg inline-block"
        >
          Start Building
        </Link>
      </header>

      {/* Features Section */}
      <section className="flex flex-wrap justify-center gap-8 py-16 px-6 bg-gray-50">
        <div className="bg-white p-8 rounded-xl shadow-md w-full max-w-xs text-left border border-gray-100 hover:-translate-y-1 transition-transform duration-300">
          <h3 className="text-xl font-bold text-slate-800 mb-2">🚀 Custom C Runtime</h3>
          <p className="text-gray-600">Direct interaction with Linux Kernel Namespaces and Cgroups v1 for true isolation.</p>
        </div>

        <div className="bg-white p-8 rounded-xl shadow-md w-full max-w-xs text-left border border-gray-100 hover:-translate-y-1 transition-transform duration-300">
          <h3 className="text-xl font-bold text-slate-800 mb-2">⚖️ Priority Scheduler</h3>
          <p className="text-gray-600">Intelligent Node.js background worker that throttles CPU resources dynamically.</p>
        </div>

        <div className="bg-white p-8 rounded-xl shadow-md w-full max-w-xs text-left border border-gray-100 hover:-translate-y-1 transition-transform duration-300">
          <h3 className="text-xl font-bold text-slate-800 mb-2">📊 Live Monitoring</h3>
          <p className="text-gray-600">Real-time visualization of memory usage and container logs via React.</p>
        </div>
      </section>
    </div>
  );
}

export default Home;