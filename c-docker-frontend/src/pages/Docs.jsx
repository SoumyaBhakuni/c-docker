import React from 'react';
// NO CSS IMPORT NEEDED!

function Docs() {
  return (
    <div className="p-8 flex justify-center min-h-screen bg-gray-50">
      <div className="max-w-3xl text-left w-full bg-white p-8 rounded-lg shadow-sm border border-gray-200">
        <h1 className="text-3xl font-bold text-gray-800 mb-8 border-b pb-4">Documentation & Architecture</h1>
        
        <div className="space-y-10">
          <section>
            <h2 className="text-2xl font-bold text-gray-800 border-b-2 border-blue-500 pb-2 mb-4">
              1. Why Cgroups v1?
            </h2>
            <p className="text-gray-600 leading-relaxed text-lg">
              We deliberately chose <strong className="text-gray-900 font-semibold">Cgroups v1</strong> over v2 for educational clarity. v1 exposes separate directory hierarchies for <code className="bg-gray-100 text-red-600 px-1 py-0.5 rounded font-mono text-sm border border-gray-200">memory</code> and <code className="bg-gray-100 text-red-600 px-1 py-0.5 rounded font-mono text-sm border border-gray-200">cpu</code>, making it easier to visualize how the kernel allocates resources. It allows us to write raw bytes to <code className="bg-gray-100 text-red-600 px-1 py-0.5 rounded font-mono text-sm border border-gray-200">memory.limit_in_bytes</code> directly.
            </p>
          </section>

          <section>
            <h2 className="text-2xl font-bold text-gray-800 border-b-2 border-blue-500 pb-2 mb-4">
              2. Security: pivot_root vs chroot
            </h2>
            <p className="text-gray-600 leading-relaxed text-lg">
              While <code className="bg-gray-100 text-red-600 px-1 py-0.5 rounded font-mono text-sm border border-gray-200">chroot</code> changes the apparent root directory, it is not secure against root processes. We used <code className="bg-gray-100 text-red-600 px-1 py-0.5 rounded font-mono text-sm border border-gray-200">pivot_root</code>, a system call that physically swaps the root mount, making the host filesystem mathematically inaccessible to the container.
            </p>
          </section>

          <section>
            <h2 className="text-2xl font-bold text-gray-800 border-b-2 border-blue-500 pb-2 mb-4">
              3. The "Ghost File" Solution
            </h2>
            <p className="text-gray-600 leading-relaxed text-lg">
              To enable live logging, we implemented a <strong className="text-gray-900 font-semibold">Bind Mount</strong> strategy. The C daemon mounts the host's <code className="bg-gray-100 text-red-600 px-1 py-0.5 rounded font-mono text-sm border border-gray-200">/tmp/c-docker-logs</code> directory <em className="italic text-gray-800">into</em> the container before it is isolated. This creates a "wormhole" for data to escape the container jail.
            </p>
          </section>
        </div>
      </div>
    </div>
  );
}

export default Docs;