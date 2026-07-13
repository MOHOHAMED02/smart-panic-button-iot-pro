/*
  ================================================
    שם :מוחמד שבלי
  שרת WebSocket + HTTP למערכת לחצן מצוקה
  הרצה:  npm install ws express   ואז   node server.js
  ================================================
*/

const WebSocket = require("ws");
const express = require("express");
const path = require("path");
const http = require("http");

const PORT = 3000;

const app = express();
const server = http.createServer(app);


// מגיש את דף האינטרנט מתיקיית public
app.use(express.static(__dirname));

// שני שרתי WebSocket נפרדים
const espWss = new WebSocket.Server({ noServer: true });
const browserWss = new WebSocket.Server({ noServer: true });


server.on("upgrade", (req, socket, head) => {

  if (req.url === "/status") {
    browserWss.handleUpgrade(req, socket, head, (ws) => {
      browserWss.emit("connection", ws, req);
    });

  } else {

    espWss.handleUpgrade(req, socket, head, (ws) => {
      espWss.emit("connection", ws, req);
    });
  }
});

// حفظ آخر حالة
let lastStatus = null;
const espClients = new Set();
const browserClients = new Set();

function broadcastToBrowsers(jsonStr) {

  browserClients.forEach((client) => {

    if (client.readyState === WebSocket.OPEN) {
      client.send(jsonStr);

    }
  });
}

// ---------- חיבורי ESP ----------

espWss.on("connection", (ws) => {

  console.log("ESP device connected");
  espClients.add(ws);

  ws.on("message", (message) => {
    try {
      const data = JSON.parse(message);
      if (data.device_id && data.status) {
        // תיקון כאן
        console.log(`From ${data.device_id}: ${data.status}`);

        lastStatus = data;
        broadcastToBrowsers(
          JSON.stringify(data)
        );
      }

    } catch (err) {

      console.error(
        "Invalid message from ESP:",
        message.toString()
      );
    }
  });


  ws.on("close", () => {

    console.log("ESP disconnected");
    espClients.delete(ws);

    broadcastToBrowsers(
      JSON.stringify({
        device_id: "ESP01",
        status: "OFFLINE"
      })
    );
  });
});

// ---------- חיבורי דפדפן ----------

browserWss.on("connection", (ws) => {
  console.log("Browser connected");
  browserClients.add(ws);
  if (lastStatus) {
    ws.send(
      JSON.stringify(lastStatus)
    );
  }

  ws.on("message", (message) => {
    try {
      const data = JSON.parse(message);
      if (data.command === "cancel") {
        console.log(
          "Cancel command received from browser"
        );
        espClients.forEach((esp) => {

          if (esp.readyState === WebSocket.OPEN) {
            esp.send(
              JSON.stringify({
                command: "cancel"
              })
            );
          }
        });
      }
    } catch (err) {
      console.error(
        "Invalid message from browser:",
        message.toString()
      );
    }
  });

  ws.on("close", () => {

    console.log("Browser disconnected");

    browserClients.delete(ws);

  });
});

// تشغيل السيرفر
server.listen(PORT, () => {

  // תיקון כאן
  console.log(`Server running on http://localhost:${PORT}`);

  // תיקון כאן
  console.log(`ESP connects to ws://<server-ip>:${PORT}/`);

  // תיקון כאן
  console.log(`Browser page at http://<server-ip>:${PORT}/`);


});