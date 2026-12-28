// Web page : main page (/)
// Stored in flash (PROGMEM), sent with server.send_P()

const char PAGE_INDEX[] PROGMEM = R"rawliteral(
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
  <h2>bicoqueEVSE</h2>
  <p align=center>
    <i id="icone_chargeStation" class="fas fa-charging-station" style="color:#BDBDBD;font-size: 48px;"></i>
    <i id="icone_chargeEV" class="fas fa-car" style="color:#BDBDBD;font-size: 48px;"></i>
  </p>

  <p><center><span id=evse_status style="text-align: center;">-</span></center></p>

    <p>
    <ul class="list-group">
      <li class="list-group-item">Hardware Current Limit<span class="pull-right"><span id=hw_current>-</span> A</span></li>
      <li class="list-group-item">Actual Current Limit<span class="pull-right">
<select id=actual_current onChange="powerUpdate()">
<option value=6>6</option>
<option value=7>7</option>
<option value=8>8</option>
<option value=9>9</option>
<option value=10>10</option>
<option value=11>11</option>
<option value=12>12</option>
<option value=13>13</option>
<option value=14>14</option>
<option value=15>15</option>
<option value=16>16</option>
<option value=17>17</option>
<option value=18>18</option>
<option value=19>19</option>
<option value=20>20</option>
<option value=21>21</option>
<option value=22>22</option>
<option value=23>23</option>
<option value=24>24</option>
<option value=25>25</option>
<option value=26>26</option>
<option value=27>27</option>
<option value=28>28</option>
<option value=29>29</option>
<option value=30>30</option>
<option value=31>31</option>
<option value=32>32</option>
</select>
</span> A</span></li>
      <li class="list-group-item">Consommation Actuelle<span class="pull-right"><span id=actual_conso>-</span> kWh</span></li>
      <li class="list-group-item">Derniere Consommation<span class="pull-right"><span id=last_conso>-</span> kWh</span></li>
      <li class="list-group-item">Consommation Total<span class="pull-right"><span id=total_conso>-</span> kWh</span></li>
    </ul>
    </p>

  <p>
    <div class="hidden" id="evseActivate" align=center><button id="buttonActivate" type="button" class="btn btn-success" onclick="activateEVSE()">Activate EVSE</button></div>
    <div class="hidden" id="evseDeactivate" align=center><button id="buttonDeactivate" type="button" class="btn btn-danger" onclick="deactivateEVSE()">Deactivate EVSE</button></div>
  </p>


<footer style="position: absolute;bottom: 0;width: 100%;max-width: 520px;height: 30px;">
    <div class="pull-right">
                <a href="/config">Configuration</a>
    </div>
</footer>


</div>
</body>



<script>


function activateEVSE()
{
  var xhr = new XMLHttpRequest();
  xhr.open("POST", '/api/status', true);
  xhr.setRequestHeader("Content-Type", "application/json");
  xhr.onreadystatechange = function () {
    if (xhr.readyState === 4 && xhr.status === 200) {
        var json = JSON.parse(xhr.responseText);
        console.log(json);
    }
  };
  var data = JSON.stringify({"action": "on"});
  xhr.send(data);
}
function deactivateEVSE()
{
  var xhr = new XMLHttpRequest();
  xhr.open("POST", '/api/status', true);
  xhr.setRequestHeader("Content-Type", "application/json");
  xhr.onreadystatechange = function () {
    if (xhr.readyState === 4 && xhr.status === 200) {
        var json = JSON.parse(xhr.responseText);
        console.log(json);
    }
  };
  var data = JSON.stringify({"action": "off"});
  xhr.send(data);
}

function powerUpdate()
{
  var xhr = new XMLHttpRequest();
  xhr.open("POST", '/api/power', true);
  xhr.setRequestHeader("Content-Type", "application/json");
  xhr.onreadystatechange = function () {
    if (xhr.readyState === 4 && xhr.status === 200) {
        var json = JSON.parse(xhr.responseText);
        console.log(json);
    }
  };

  var data = '{"action": ' + document.getElementById("actual_current").value  + '}';
  xhr.send(data);
}


function getData()
{
  var xhttp = new XMLHttpRequest();

  xhttp.onreadystatechange = function()
  {
    if (this.readyState == 4 && this.status == 200)
    {
      const obj = JSON.parse(this.responseText);
      // console.log(obj.version);
      document.getElementById("hw_current").innerHTML = obj.powerHardwareLimit;
      document.getElementById("actual_current").selectedIndex = (obj.currentLimit - 6);
      document.getElementById("actual_conso").innerHTML = (obj.consumptionActual / 1000).toFixed(3);
      document.getElementById("last_conso").innerHTML = (obj.consumptionLastCharge / 1000).toFixed(3);
      document.getElementById("total_conso").innerHTML = (obj.consumptions / 1000).toFixed(0);


      // console.log(obj.status);

      if (obj.status == 0)
      {
        document.getElementById("icone_chargeStation").style.color = "#BDBDBD";
        document.getElementById("icone_chargeEV").style.color = "#BDBDBD";
      }
      if (obj.status == 1)
      {
        document.getElementById("icone_chargeStation").style.color = "#059e8a";
        document.getElementById("icone_chargeEV").style.color = "#BDBDBD";
      }
      if (obj.status == 2)
      {
        document.getElementById("icone_chargeStation").style.color = "#059e8a";
        document.getElementById("icone_chargeEV").style.color = "#059e8a";
      }
      if (obj.status > 2)
      {
        document.getElementById("icone_chargeStation").style.color = "#059e8a";
        document.getElementById("icone_chargeEV").style.color = "#0277BD";
      }


      document.getElementById("evse_status").innerHTML = obj.statusName;

      if (obj.enable == 1)
      {
        $("#evseActivate").addClass('hidden');
        $("#evseDeactivate").removeClass('hidden');
      }
      else
      {
        $("#evseActivate").removeClass('hidden');
        $("#evseDeactivate").addClass('hidden');
      }


      //document.getElementById("").innerHTML = obj.;
    }
  };
  xhttp.open("GET", "/jsonInfo", true);
  xhttp.send();
}



getData();
setInterval(getData, 10000);

</script>
</html>
)rawliteral";
