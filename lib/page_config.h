// Web page : configuration (/config)
// Stored in flash (PROGMEM), sent with server.send_P()

const char PAGE_CONFIG[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <link rel="stylesheet" href="https://maxcdn.bootstrapcdn.com/bootstrap/3.4.1/css/bootstrap.min.css">
  <script src="https://ajax.googleapis.com/ajax/libs/jquery/3.5.1/jquery.min.js"></script>
  <script src="https://maxcdn.bootstrapcdn.com/bootstrap/3.4.1/js/bootstrap.min.js"></script>

  <link rel="stylesheet" href="https://use.fontawesome.com/releases/v5.7.2/css/all.css" integrity="sha384-fnmOCqbTlWIlj8LyTjo7mOUStjsKC4pOpQbqyi7RrhN7udi9RwhKkMHpvLbHG9Sr" crossorigin="anonymous">

</head>
<body>

<div class="container" style="width: 80%; margin: auto;max-width: 564px">
  <h2>bicoqueEVSE - configuration</h2>

    <p>
    <ul class="list-group">
      <li class="list-group-item">
        <p>Wifi</p>
        <p>
          <ul class="list-group">
          <li class="list-group-item">Enable<span class="pull-right"><input type="checkbox" data-toggle="toggle" id=wifi_enable onChange="wifiEnableUpdate()"></span></li>
          <li class="list-group-item">Ssid<span class="pull-right"><input type="text" value=ssid id=wifi_ssid></span></li>
          <li class="list-group-item">Password<span class="pull-right"><input type="text" value=password id=wifi_password></span></li>
          </ul>
        </p>
        <p align=right>
          <input type="button" value="update" onclick="wifiUpdate()">
        </p>
      </li>
      <li class="list-group-item">
        <p>EVSE</p>
        <p>
          <ul class="list-group">
          <li class="list-group-item">AutoStart<span class="pull-right"><input type="checkbox" data-toggle="toggle" id=evse_autostart onChange="evseAutostartUpdate()"></span></li>
          </ul>
        </p>
      </li>
      <li class="list-group-item">
        <p>Global</p>
        <p>
          <ul class="list-group">
          <li class="list-group-item">alreadyStart<span class="pull-right"><input type="checkbox" data-toggle="toggle" id=global_alreadyStart onChange="globalAlreadyStartUpdate()"></span></li>
          <li class="list-group-item">softName<span class="pull-right" id=global_softName></span></li>
          </ul>
        </p>
      </li>
    </ul>
    </p>
</div>
</body>



<script>
function getData()
{
  var xhttp = new XMLHttpRequest();

  xhttp.onreadystatechange = function()
  {
    if (this.readyState == 4 && this.status == 200)
    {
      const obj = JSON.parse(this.responseText);
      console.log(obj.wifi);
      //document.getElementById("wifi_ssid").innerHTML = obj.wifi.ssid;
      var wifiPrefered = obj.wifi.list[obj.wifi.prefered] || {"ssid": "", "password": ""};
      document.getElementById("wifi_ssid").value = wifiPrefered.ssid;
      document.getElementById("wifi_password").value = wifiPrefered.password;
      document.getElementById("wifi_enable").checked = obj.wifi.enable;

      document.getElementById("evse_autostart").checked = obj.evse.autoStart;

      document.getElementById("global_alreadyStart").checked = obj.alreadyStart;
      document.getElementById("global_softName").innerHTML = obj.softName;
    }
  };
  xhttp.open("GET", "/api/config", true);
  xhttp.send();
}

function wifiEnableUpdate()
{
  var xhr = new XMLHttpRequest();
  var url = "/write?wifienable=";

  if (document.getElementById("wifi_enable").checked == true)
  {
    url = url + "1";
  }
  else
  {
    url = url + "0";
  }
  xhr.onreadystatechange = function () {
    if (xhr.readyState === 4 && xhr.status === 200) {
        // console.log(xhr.responseText);
    }
  };

  xhr.open("GET", url, true);
  xhr.send();
}

function evseAutostartUpdate()
{
  var xhr = new XMLHttpRequest();
  var url = "/write?autostart=";

  if (document.getElementById("evse_autostart").checked == true)
  {
    url = url + "1";
  }
  else
  {
    url = url + "0";
  }
  xhr.onreadystatechange = function () {
    if (xhr.readyState === 4 && xhr.status === 200) {
        // console.log(xhr.responseText);
    }
  };

  xhr.open("GET", url, true);
  xhr.send();
}

function globalAlreadyStartUpdate()
{
  var xhr = new XMLHttpRequest();
  var url = "/write?alreadyboot=";

  if (document.getElementById("global_alreadyStart").checked == true)
  {
    url = url + "1";
  }
  else
  {
    url = url + "0";
  }
  xhr.onreadystatechange = function () {
    if (xhr.readyState === 4 && xhr.status === 200) {
        // console.log(xhr.responseText);
    }
  };

  xhr.open("GET", url, true);
  xhr.send();
}

function wifiUpdate()
{
  var xhr = new XMLHttpRequest();
  var url = "/setting?ssid=" + encodeURIComponent(document.getElementById("wifi_ssid").value) + "&pass=" + encodeURIComponent(document.getElementById("wifi_password").value);

  xhr.onreadystatechange = function () {
    if (xhr.readyState === 4 && xhr.status === 200) {
        // console.log(xhr.responseText);
    }
  };

  xhr.open("GET", url, true);
  xhr.send();
}

getData();
//setInterval(getData, 10000);

</script>
</html>

)rawliteral";
