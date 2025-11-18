// server.js (Final Version)

import express from 'express';
import sqlite3 from 'sqlite3';
import { open } from 'sqlite';
import net from 'net';    // For sockets
import cors from 'cors';
import fs from 'fs/promises'; // To read Cgroup files
import path from 'path';      // To build Cgroup paths
import os from 'os';          // For process killing
import { constants } from 'crypto'; // For SIGKILL

// --- Config ---
const PORT = 5000;
const DB_PATH = '../containers.db'; 
const SOCKET_PATH = "/tmp/cdocker.sock";
const CGROUP_BASE = "/sys/fs/cgroup";
const LOG_DIR = "/tmp/c-docker-logs"; // <-- NEW

const app = express();
app.use(express.json()); 
app.use(cors()); 

let db; // Database connection object

// --- API Endpoints ---

// GET /api/containers (Unchanged)
app.get('/api/containers', async (req, res) => {
    try {
        const containers = await db.all("SELECT * FROM containers ORDER BY id DESC");
        res.json(containers);
    } catch (e) {
        console.error("Failed to fetch containers:", e);
        res.status(500).json({ status: "error", message: e.message });
    }
});

// GET /api/containers/<pid>/stats (Unchanged)
app.get('/api/containers/:pid/stats', async (req, res) => {
    const { pid } = req.params;
    if (!/^\d+$/.test(pid)) {
      return res.status(400).json({ status: "error", message: "Invalid PID" });
    }
    const stats = { mem_usage: 0, mem_limit: 0 };
    try {
        const memUsagePath = path.join(CGROUP_BASE, 'memory', 'c-docker', pid, 'memory.usage_in_bytes');
        const memUsageData = await fs.readFile(memUsagePath, 'utf8');
        stats.mem_usage = parseInt(memUsageData.trim(), 10);
        const memLimitPath = path.join(CGROUP_BASE, 'memory', 'c-docker', pid, 'memory.limit_in_bytes');
        const memLimitData = await fs.readFile(memLimitPath, 'utf8');
        stats.mem_limit = parseInt(memLimitData.trim(), 10);
        res.json(stats);
    } catch (e) {
        res.status(404).json({ status: "error", message: `Stats not found for PID ${pid}. Container may be stopped.` });
    }
});

// POST /api/containers/start (Unchanged, already supports 'volume')
app.post('/api/containers/start', async (req, res) => {
    const data = req.body;
    console.log(`Received start request:`, data);
    let commandStr = "run";
    try {
        if (data.overlay) commandStr += " --overlay";
        if (data.memory_limit) commandStr += ` --mem ${data.memory_limit}`;
        if (data.cpu_quota) commandStr += ` --cpu-quota ${data.cpu_quota}`;
        // --- THIS IS FOR BONUS FEATURE 3 ---
        if (data.volume) commandStr += ` -v ${data.volume}`;
        // --- END ---
        
        if (!data.command) {
            return res.status(400).json({ status: "error", message: "No command specified" });
        }
        commandStr += ` ${data.command}\n`; 
    } catch (e) {
        return res.status(400).json({ status: "error", message: `Failed to build command: ${e.message}` });
    }
    console.log(`Sending command to daemon: ${commandStr.trim()}`);
    try {
        const { host_pid, ip_address } = await sendCommandToDaemon(commandStr);
        console.log(`Received from daemon: PID=${host_pid}, IP=${ip_address}`);
        const result = await db.run(
            `INSERT INTO containers 
            (name, host_pid, ip_address, status, priority, memory_limit, cpu_quota)
            VALUES (?, ?, ?, ?, ?, ?, ?)`,
            [
                data.name || 'unnamed',
                host_pid,
                ip_address,
                'running',
                data.priority || 'low',
                data.memory_limit || null,
                data.cpu_quota || null
            ]
        );
        const newContainer = await db.get("SELECT * FROM containers WHERE id = ?", result.lastID);
        res.status(201).json(newContainer); 
    } catch (e) {
        console.error("Failed to start container:", e);
        res.status(500).json({ status: "error", message: e.message });
    }
});


// --- NEW (Bonus Feature 1): Stop Container ---
app.post('/api/containers/:pid/stop', async (req, res) => {
    const { pid } = req.params;
    if (!/^\d+$/.test(pid)) {
      return res.status(400).json({ status: "error", message: "Invalid PID" });
    }
    
    console.log(`Received stop request for PID: ${pid}`);

    try {
        // 1. Kill the process
        // (Use SIGKILL signal. 0 is a signal number for testing existence, but we want to kill)
        // We send SIGKILL (9)
        process.kill(parseInt(pid, 10), 'SIGKILL');
        console.log(`Killed process ${pid}`);
    } catch (e) {
        console.warn(`Failed to kill process ${pid}: ${e.message}. It may already be stopped.`);
    }

    try {
        // 2. Clean up Cgroups
        const memPath = path.join(CGROUP_BASE, 'memory', 'c-docker', pid);
        await fs.rm(memPath, { recursive: true, force: true });
        
        const cpuPath = path.join(CGROUP_BASE, 'cpu,cpuacct', 'c-docker', pid);
        await fs.rm(cpuPath, { recursive: true, force: true });
        console.log(`Cleaned up cgroups for ${pid}`);

        // 3. Update status in DB
        await db.run("UPDATE containers SET status = 'stopped' WHERE host_pid = ?", pid);
        console.log(`Updated DB for ${pid}`);
        
        res.json({ status: "success", message: `Container ${pid} stopped.` });
    } catch (e) {
        console.error(`Error during cleanup for ${pid}:`, e);
        res.status(500).json({ status: "error", message: e.message });
    }
});

// --- NEW (Bonus Feature 2): Get Container Logs ---
app.get('/api/containers/:pid/logs', async (req, res) => {
    const { pid } = req.params;
    if (!/^\d+$/.test(pid)) {
      return res.status(400).json({ status: "error", message: "Invalid PID" });
    }
    
    const logPath = path.join(LOG_DIR, `${pid}.log`);
    
    try {
        const logData = await fs.readFile(logPath, 'utf8');
        res.type('text/plain').send(logData);
    } catch (e) {
        res.status(440).type('text/plain').send(`Logs not found for PID ${pid}. Container may be starting or logs failed.\n\n${e.message}`);
    }
});


// --- Helper Function (Unchanged) ---
function sendCommandToDaemon(commandStr) {
    // ... (This function is identical to the previous version) ...
    return new Promise((resolve, reject) => {
        const client = net.createConnection({ path: SOCKET_PATH });
        client.on('connect', () => { client.write(commandStr); });
        client.on('data', (data) => {
            const response = data.toString().trim();
            if (!response || !response.includes(',')) {
                return reject(new Error(`Invalid response from daemon: ${response}`));
            }
            const [pid, ip] = response.split(',');
            client.end(); 
            resolve({ host_pid: parseInt(pid, 10), ip_address: ip });
        });
        client.on('error', (err) => {
            reject(new Error(`Failed to connect to c-docker-d: ${err.message}`));
        });
    });
}

// --- Scheduler Implementation (Unchanged) ---
async function runScheduler() {
    // ... (This function is identical to the previous version) ...
    console.log("Scheduler tick...");
    try {
        const containers = await db.all("SELECT * FROM containers WHERE status = 'running'");
        const highPriorityExists = containers.some(c => c.priority === 'high');
        const lowPriorityContainers = containers.filter(c => c.priority === 'low');
        if (highPriorityExists) {
            console.log("Scheduler: High-priority task detected. Throttling low-priority tasks.");
            for (const container of lowPriorityContainers) {
                const quotaPath = path.join(CGROUP_BASE, 'cpu,cpuacct', 'c-docker', String(container.host_pid), 'cpu.cfs_quota_us');
                try { await fs.writeFile(quotaPath, "10000"); } catch (e) { /* ignore */ }
            }
        } else {
            console.log("Scheduler: No high-priority tasks. Un-throttling low-priority tasks.");
            for (const container of lowPriorityContainers) {
                const quotaPath = path.join(CGROUP_BASE, 'cpu,cpuacct', 'c-docker', String(container.host_pid), 'cpu.cfs_quota_us');
                try { await fs.writeFile(quotaPath, "-1"); } catch (e) { /* ignore */ }
            }
        }
    } catch (e) {
        console.error("Scheduler error:", e.message);
    }
}


// --- Server Start (Unchanged) ---
async function startServer() {
    // ... (This function is identical to the previous version) ...
    try {
        db = await open({
            filename: DB_PATH,
            driver: sqlite3.Database
        });
        console.log("Database connected successfully.");
        app.listen(PORT, '0.0.0.0', () => {
            console.log(`Backend API server running on http://localhost:${PORT}`);
            console.log("Starting background scheduler (runs every 5 seconds)...");
            setInterval(runScheduler, 5000); 
        });
    } catch (e) {
        console.error("Failed to start server:", e.message);
        process.exit(1);
    }
}

startServer();