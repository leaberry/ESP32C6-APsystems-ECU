const char otaIndex[] PROGMEM = R"=====(
<!doctype html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Firmware update · APsystems ECU</title><link rel="icon" href="/favicon.ico"><link rel="stylesheet" type="text/css" href="/stylesheet?v=1.5.0"></head><body><header class="topbar"><a class="brand" href="/">ESP32-C6 ECU</a><nav class="nav"><a class="button secondary" href="/menu">Menu</a></nav></header><main class="page"><div class="eyebrow">8 MB OTA installation</div><h1>Firmware update</h1><p>Upload the application <code>.bin</code> from an 8 MB OTA release. Configuration, inverter pairing, network settings and energy records remain in their data partitions.</p><div class="alert">Keep the ECU powered and do not close this page while the image is being written. Verify the release filename and build information before installing.</div><form id="upload" class="form-card section"><div class="field"><label for="image">Firmware image</label><input id="image" type="file" name="update" accept=".bin,application/octet-stream" required><span class="help">Use the application OTA image, not the merged USB-flashing image.</span></div><div class="field"><label><input id="saveToday" type="checkbox" checked> Save today's total before updating</label><span class="help">Waits for the current poll to finish, then saves today's total before uploading. Production after that point is outside the checkpoint. If saving fails, the update stops. Hourly charts are not saved. Uncheck only if you accept losing unsaved totals.</span></div><progress id="progress" value="0" max="100" style="width:100%"></progress><p id="status" class="muted">Waiting for a file.</p><div class="actions"><button type="submit">Install firmware</button><a class="button secondary" href="/menu">Cancel</a><a id="reboot" class="button" style="display:none" href="/reboot">Restart ECU</a></div></form></main><script>
document.getElementById('upload').addEventListener('submit',async e=>{
 e.preventDefault();
 const file=document.getElementById('image').files[0];
 if(!file)return;
 const button=e.target.querySelector('button[type=submit]'),status=document.getElementById('status');
 const bar=document.getElementById('progress'),reboot=document.getElementById('reboot');
 const save=document.getElementById('saveToday');
 if(button.disabled)return;
 button.disabled=true;save.disabled=true;reboot.style.display='none';bar.value=0;
 function done(message){button.disabled=false;save.disabled=false;status.textContent=message}
 status.textContent='Preparing firmware update. Waiting for the current operation to finish...';
 try{
  const response=await fetch('/firmware/prepare?saveToday='+(save.checked?'1':'0'),
    {method:'POST',headers:{'X-ECU-Prepare':'1'}});
  const ticket=await response.text();
  if(!response.ok)return done('Update failed: '+ticket);
  if(!/^[0-9a-f]{16}$/.test(ticket))return done('Unexpected preparation response. No firmware sent.');
  const data=new FormData();data.append('update',file);
  const xhr=new XMLHttpRequest();
  xhr.open('POST','/firmware/upload?ticket='+ticket);
  xhr.upload.onprogress=x=>{
   if(x.lengthComputable){bar.value=Math.round(x.loaded/x.total*100);status.textContent='Uploading and writing: '+bar.value+'%'}
  };
  xhr.onload=()=>{
   done(xhr.status===200?'Firmware accepted. Restart when ready.':'Update failed: '+xhr.responseText);
   if(xhr.status===200)reboot.style.display='inline-flex';
  };
  xhr.onerror=xhr.onabort=()=>done('Connection failed during upload. Reload the page and check the ECU before retrying.');
  xhr.send(data);
 }catch(error){done('Update interrupted. Check the ECU before retrying.')}
});
</script></body></html>
)=====";
