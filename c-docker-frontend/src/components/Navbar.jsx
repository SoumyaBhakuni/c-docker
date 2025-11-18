import React from 'react';
import { Link } from 'react-router-dom';

function Navbar() {
  return (
    <nav className="flex justify-between items-center px-8 py-4 bg-slate-800 text-white shadow-md">
      <div className="text-xl font-bold tracking-wider">c-docker</div>
      <div className="space-x-6 font-medium">
        <Link to="/" className="hover:text-blue-300 transition-colors">Home</Link>
        <Link to="/docs" className="hover:text-blue-300 transition-colors">Documentation</Link>
        <Link to="/dashboard" className="bg-blue-600 px-4 py-2 rounded hover:bg-blue-700 transition-colors">Launch Dashboard</Link>
      </div>
    </nav>
  );
}
export default Navbar;