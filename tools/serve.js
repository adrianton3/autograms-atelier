'use strict'

// Serves the web pages in this repository, only to this computer.
//
// Usage: npm start
//    or: node tools/serve.js [port = 8000]

const fs = require('fs/promises')
const http = require('http')
const path = require('path')

const root = path.join(__dirname, '..')
const host = '127.0.0.1' // other computers on the network cannot connect to this one

// the pages need nothing else, so everything else in the folder is not found
const types = {
    '.html': 'text/html; charset=utf-8',
    '.js': 'text/javascript; charset=utf-8',
}

function getFilePath (url) {
    const pathname = decodeURIComponent(new URL(url, `http://${host}`).pathname)
    const filePath = path.join(root, pathname.endsWith('/') ? `${pathname}index.html` : pathname)

    if (!filePath.startsWith(root + path.sep) || !types[path.extname(filePath)]) {
        throw new Error('nothing to serve')
    }

    return filePath
}

async function handleRequest (request, response) {
    try {
        const filePath = getFilePath(request.url)
        const content = await fs.readFile(filePath)

        // without `no-cache` the browser may keep using old files after a change
        response.writeHead(200, { 'Content-Type': types[path.extname(filePath)], 'Cache-Control': 'no-cache' })
        response.end(content)
    } catch {
        // there is no such file, it is none of the types above or the address is not valid
        response.writeHead(404, { 'Content-Type': 'text/plain' })
        response.end('Not found')
    }
}

const port = Number(process.argv[2] ?? 8000)

http.createServer(handleRequest)
    .on('error', (error) => {
        console.error(error.code === 'EADDRINUSE'
            ? `Port ${port} is already in use, try another one: npm start -- ${port + 1}`
            : error.message)
        process.exitCode = 1
    })
    .listen(port, host, () => { console.log(`http://${host}:${port}/ - stop with ctrl + c`) })
