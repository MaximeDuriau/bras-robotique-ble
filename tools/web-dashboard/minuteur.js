// Minuteur du signal de présence, dans un worker : voir signalerPresence() dans app.js.
// Reçoit la période en ms, puis envoie un message à chaque période.
onmessage = (e) => setInterval(() => postMessage(null), e.data);
