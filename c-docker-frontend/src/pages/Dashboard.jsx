import React, { useState, useEffect, useCallback } from 'react';
import axios from 'axios';
// NO CSS IMPORT NEEDED!

const API_URL = 'http://localhost:5000';

/* --- LOGS MODAL --- */
function LogModal({ pid, onClose }) {
  const [logs, setLogs] = useState("Loading logs...");
  
  const fetchLogs = useCallback(async () => {
    try {
      const res = await axios.get(`${API_URL}/api/containers/${pid}/logs`);
      setLogs(res.data);
    } catch (e) {
      setLogs(e.response ? e.response.data : e.message);
    }
  }, [pid]);

  useEffect(() => {
    fetchLogs();
    const interval = setInterval(fetchLogs, 2000);
    return () => clearInterval(interval);
  }, [fetchLogs]);

  return (
    <div className="fixed inset-0 bg-black/50 flex items-center justify-center z-50 p-4" onClick={onClose}>
      <div className="bg-white w-full max-w-4xl h-[80vh] rounded-lg flex flex-col shadow-2xl overflow-hidden" onClick={e => e.stopPropagation()}>
        <div className="flex justify-between items-center p-4 bg-gray-100 border-b border-gray-200">
          <h2 className="text-lg font-bold text-gray-700 font-mono">Logs (PID: {pid})</h2>
          <button className="text-gray-500 hover:text-red-600 text-2xl leading-none px-2" onClick={onClose}>&times;</button>
        </div>
        <pre className="flex-1 bg-gray-900 text-green-400 font-mono p-4 overflow-y-auto text-sm whitespace-pre-wrap">
          {logs}
        </pre>
      </div>
    </div>
  );
}

/* --- CONTAINER CARD --- */
function Container({ container, onUpdateStats, onStop }) {
  const [viewingLogs, setViewingLogs] = useState(false);

  useEffect(() => {
    if (container.status !== 'running') return;
    const fetchStats = async () => {
      try {
        const res = await axios.get(`${API_URL}/api/containers/${container.host_pid}/stats`);
        onUpdateStats(container.id, res.data); 
      } catch (e) {
        onUpdateStats(container.id, { stopped: true });
      }
    };
    fetchStats();
  }, [container.host_pid, container.id, container.status, onUpdateStats]);

  const handleStop = async () => {
    if (!window.confirm(`Stop container ${container.host_pid}?`)) return;
    try {
      await axios.post(`${API_URL}/api/containers/${container.host_pid}/stop`);
      onStop(container.id);
    } catch (e) { alert(e.message); }
  };

  const memUsage = container.stats ? (container.stats.mem_usage / 1024 / 1024).toFixed(2) : 0;
  const memLimit = container.stats ? (container.stats.mem_limit / 1024 / 1024).toFixed(2) : 0;
  const memPercent = container.stats ? (container.stats.mem_usage / container.stats.mem_limit) * 100 : 0;
  const isStopped = container.status === 'Stopped' || container.stats?.stopped;

  return (
    <>
      {viewingLogs && <LogModal pid={container.host_pid} onClose={() => setViewingLogs(false)} />}
      
      <div className={`bg-white rounded-lg p-5 mb-4 shadow-sm border-l-4 transition-all ${isStopped ? 'border-gray-400 opacity-60' : 'border-green-500'}`}>
        <div className="flex justify-between items-start mb-3">
          <div>
            <h3 className="text-lg font-bold text-gray-800">{container.name}</h3>
            <span className="inline-block bg-gray-100 text-gray-500 text-xs px-2 py-0.5 rounded mt-1 font-mono">PID: {container.host_pid}</span>
          </div>
          <div className="flex gap-2">
            <button 
              onClick={() => setViewingLogs(true)} 
              disabled={isStopped}
              className="px-3 py-1 text-sm bg-blue-600 text-white rounded hover:bg-blue-700 disabled:bg-gray-400 transition-colors"
            >
              Logs
            </button>
            <button 
              onClick={handleStop} 
              disabled={isStopped}
              className="px-3 py-1 text-sm bg-red-500 text-white rounded hover:bg-red-600 disabled:bg-gray-400 transition-colors"
            >
              Stop
            </button>
          </div>
        </div>
        
        <div className="grid grid-cols-2 gap-4 text-sm text-gray-600 mb-3">
          <p><strong className="text-gray-900">IP:</strong> {container.ip_address}</p>
          <p><strong className="text-gray-900">Priority:</strong> 
            <span className={`ml-2 px-2 py-0.5 rounded text-xs font-bold uppercase ${container.priority === 'high' ? 'bg-yellow-100 text-orange-700' : 'bg-gray-200 text-gray-700'}`}>
              {container.priority}
            </span>
          </p>
        </div>

        {!isStopped ? (
          <div className="mt-3">
            <div className="flex justify-between text-xs font-semibold text-gray-500 mb-1">
              <span>Memory Usage</span>
              <span>{memUsage} / {memLimit} MB</span>
            </div>
            <div className="w-full bg-gray-200 rounded-full h-2.5 overflow-hidden">
              <div className="bg-blue-600 h-2.5 rounded-full transition-all duration-500" style={{ width: `${memPercent}%` }}></div>
            </div>
          </div>
        ) : (
          <div className="mt-2 text-sm font-bold text-gray-400 uppercase tracking-wider">Stopped</div>
        )}
      </div>
    </>
  );
}

/* --- MAIN DASHBOARD --- */
function Dashboard() {
  const [containers, setContainers] = useState([]);
  const [loading, setLoading] = useState(false);
  const [customMode, setCustomMode] = useState(false);
  
  const [formData, setFormData] = useState({
    name: 'custom-container', 
    command: '/bin/sh', 
    memory_limit: '52428800', 
    cpu_quota: '20000',      
    priority: 'low', 
    volume: ''
  });

  const fetchContainers = useCallback(async () => {
    try {
      const res = await axios.get(`${API_URL}/api/containers`);
      setContainers(prev => res.data.map(nc => {
        const old = prev.find(c => c.id === nc.id);
        return { ...nc, stats: old ? old.stats : null };
      }));
    } catch (e) { console.error(e); }
  }, []);

  useEffect(() => {
    fetchContainers();
    const interval = setInterval(fetchContainers, 3000);
    return () => clearInterval(interval);
  }, [fetchContainers]);

  const handleLaunch = async (payload) => {
    setLoading(true);
    try {
      const finalPayload = { ...payload, overlay: true };
      if (!finalPayload.volume) delete finalPayload.volume;

      const res = await axios.post(`${API_URL}/api/containers/start`, finalPayload);
      setContainers(prev => [res.data, ...prev]);
      // Remove alert, just close/reset
      setCustomMode(false); 
    } catch (e) {
      alert(`Error: ${e.response ? e.response.data.message : e.message}`);
    } finally {
      setLoading(false);
    }
  };

  const launchStaticSite = () => {
    const path = prompt("Enter full path to your HTML folder on host:");
    if (!path) return;
    handleLaunch({
      name: 'static-website',
      command: '/usr/bin/python3 -m http.server 8080', 
      memory_limit: '52428800',
      cpu_quota: '20000',
      priority: 'high',
      volume: `${path}:/var/www`
    });
  };

  const launchStressTest = () => {
    handleLaunch({
      name: 'cpu-stress-test',
      command: '/bin/sh -c "while true; do :; done"', 
      memory_limit: '104857600',
      cpu_quota: '10000', 
      priority: 'low'
    });
  };

  return (
    <div className="max-w-7xl mx-auto p-8 grid grid-cols-1 lg:grid-cols-[350px_1fr] gap-8">
      
      {/* LEFT COLUMN: CONTROLS */}
      <div className="space-y-6">
        <div className="bg-white p-6 rounded-lg shadow-sm border border-gray-100">
          <h2 className="text-xl font-bold text-gray-800 border-b pb-3 mb-4">🚀 Launchpad</h2>
          
          {!customMode ? (
            <div className="space-y-3">
              <div onClick={launchStaticSite} className="group p-4 border border-gray-200 rounded-lg hover:border-blue-500 hover:shadow-md cursor-pointer transition-all bg-gray-50">
                <h3 className="font-bold text-blue-700 group-hover:text-blue-600">🌐 Static Website</h3>
                <p className="text-sm text-gray-600">Host a local folder using Python HTTP Server.</p>
              </div>
              
              <div onClick={launchStressTest} className="group p-4 border border-gray-200 rounded-lg hover:border-red-500 hover:shadow-md cursor-pointer transition-all bg-gray-50">
                <h3 className="font-bold text-red-700 group-hover:text-red-600">🔥 Stress Test</h3>
                <p className="text-sm text-gray-600">High load task to test the Priority Scheduler.</p>
              </div>

              <div onClick={() => setCustomMode(true)} className="group p-4 border border-gray-200 rounded-lg hover:border-gray-500 hover:shadow-md cursor-pointer transition-all bg-white text-center border-dashed">
                <h3 className="font-bold text-gray-600">🛠️ Custom Container</h3>
                <p className="text-xs text-gray-400 mt-1">Configure manually</p>
              </div>
            </div>
          ) : (
            <form className="space-y-4" onSubmit={(e) => { e.preventDefault(); handleLaunch(formData); }}>
              
              <div>
                <label className="block text-xs font-bold text-gray-500 uppercase mb-1">Name</label>
                <input className="w-full p-2 border rounded text-sm focus:ring-2 focus:ring-blue-500 outline-none" value={formData.name} onChange={e => setFormData({...formData, name: e.target.value})} />
              </div>

              <div>
                <label className="block text-xs font-bold text-gray-500 uppercase mb-1">Command</label>
                <input className="w-full p-2 border rounded text-sm focus:ring-2 focus:ring-blue-500 outline-none" value={formData.command} onChange={e => setFormData({...formData, command: e.target.value})} />
              </div>

              <div>
                <label className="block text-xs font-bold text-gray-500 uppercase mb-1">Volume (Host:Guest)</label>
                <input className="w-full p-2 border rounded text-sm focus:ring-2 focus:ring-blue-500 outline-none" placeholder="/host/path:/guest/path" value={formData.volume} onChange={e => setFormData({...formData, volume: e.target.value})} />
              </div>

              <div className="grid grid-cols-2 gap-3">
                <div>
                  <label className="block text-xs font-bold text-gray-500 uppercase mb-1">RAM (Bytes)</label>
                  <input className="w-full p-2 border rounded text-sm focus:ring-2 focus:ring-blue-500 outline-none" value={formData.memory_limit} onChange={e => setFormData({...formData, memory_limit: e.target.value})} />
                </div>
                <div>
                  <label className="block text-xs font-bold text-gray-500 uppercase mb-1">CPU (us)</label>
                  <input className="w-full p-2 border rounded text-sm focus:ring-2 focus:ring-blue-500 outline-none" value={formData.cpu_quota} onChange={e => setFormData({...formData, cpu_quota: e.target.value})} />
                </div>
              </div>

              <div>
                <label className="block text-xs font-bold text-gray-500 uppercase mb-1">Priority</label>
                <select className="w-full p-2 border rounded text-sm bg-white" value={formData.priority} onChange={e => setFormData({...formData, priority: e.target.value})}>
                  <option value="low">Low</option>
                  <option value="high">High</option>
                </select>
              </div>

              <div className="flex gap-3 pt-2">
                <button type="button" onClick={() => setCustomMode(false)} className="flex-1 py-2 text-sm font-bold text-gray-600 bg-gray-200 rounded hover:bg-gray-300 transition-colors">Cancel</button>
                <button type="submit" disabled={loading} className="flex-1 py-2 text-sm font-bold text-white bg-green-600 rounded hover:bg-green-700 disabled:bg-green-400 transition-colors">
                  {loading ? 'Launching...' : 'Launch'}
                </button>
              </div>
            </form>
          )}
        </div>
      </div>

      {/* RIGHT COLUMN: MONITOR */}
      <div>
        <div className="flex items-center justify-between mb-6">
          <h2 className="text-2xl font-bold text-gray-800">📡 Live Monitor</h2>
          <div className="text-sm text-gray-500">Auto-refreshing</div>
        </div>
        
        {containers.length === 0 && (
          <div className="text-center py-12 bg-gray-50 rounded-lg border-2 border-dashed border-gray-200">
            <p className="text-gray-400">No active containers running.</p>
          </div>
        )}
        
        <div className="space-y-4">
          {containers.map(c => (
            <Container 
              key={c.id} 
              container={c} 
              onUpdateStats={(id, s) => setContainers(prev => prev.map(x => x.id===id?{...x, stats:s}:x))} 
              onStop={id => setContainers(prev => prev.map(x => x.id===id?{...x, status:'Stopped'}:x))} 
            />
          ))}
        </div>
      </div>
    </div>
  );
}

export default Dashboard;