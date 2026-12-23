# MQTT

With the transit provider **MQTT (Home Assistant)**, the device gets its departures from your own
server through an MQTT broker. Use it for a city that the firmware does not support.

## How it works

At each refresh, the device does this:

1. It connects to the broker. The client ID is the host name, for example `spojboard-A1B2C3`.
2. It subscribes to the response topic.
3. It publishes the text `request` to the request topic.
4. It waits up to 10 seconds for one message on the response topic.
5. It reads the departures and disconnects.

Your server must publish the response within these 10 seconds.

## Settings

Set these on the **Transit Data** tab. Ranges and defaults are in
[CONFIGURATION.md](CONFIGURATION.md#mqtt).

| Setting | Example |
|---|---|
| BROKER ADDRESS | `192.168.1.10` |
| PORT | `1883` |
| REQUEST TOPIC | `spojboard/request` |
| RESPONSE TOPIC | `spojboard/departures` |
| ETA MODE | Timestamp Mode |

The two topics have no default. The connection has no TLS, so use a broker in your own network.

If you have more than one device, use a different pair of topics for each device.

## Message format

```json
{
  "departures": [
    {"line": "22", "dest": "Bílá Hora", "dep": 1767225600, "plt": "A", "ac": true},
    {"line": "S9", "dest": "Hlavní nádraží", "dep": 1767225900, "plt": "", "ac": false}
  ]
}
```

| Default field name | JSON type | Required | Meaning |
|---|---|---|---|
| `line` | string or integer | yes | Line name, up to 7 bytes |
| `dest` | string or integer | yes | Destination, up to 63 bytes, UTF-8 |
| `dep` | integer or string | in Timestamp Mode | Departure time, Unix time in seconds |
| `eta` | integer or string | in ETA Mode | Minutes to the departure, 0 or more |
| `plt` | string or integer | no | Platform |
| `ac` | boolean | no | `true` shows an asterisk for air conditioning |

Rules:

- `line`, `dest` and `plt` can be a string or a whole number: `"line": "22"` and `"line": 22` give the
  same result.
- In these three fields, any other value counts as a missing field: `null`, `true`, `false`, a number
  with a decimal point or an exponent (`22.0`, `2e1`), an object or a list. An empty string `""` counts as missing too.
- `dep` and `eta` can be a number or a string that holds only a number without an exponent: `5` and
  `"5"` give the same result. The device drops decimals, so `5.7` and `"5.7"` are read as `5`. Any
  other value counts as a missing field, also `-1`, a `dep` of 0 and a `dep` in milliseconds.
- The display leaves out a departure that leaves now, so it does not show an `eta` of 0.
- For an unknown platform, send `null` or `""`, or leave the field out.
- Send at least one departure. The device treats an empty list as an error, keeps the old departures
  and asks again.
- The complete message can have up to 8 KB. The device does not receive a larger message.
- The JSON document in memory also has a limit of 8 KB, so send only the fields that the device needs.
- The departures can be in any order, because the device sorts them by time.
- The device keeps the first 24 departures and only then applies **MIN DEPARTURE TIME**. If your list
  is long, leave out the departures that are too early.
- The device ignores other fields.
- The device skips a departure if a required field is missing.

If your server uses other field names, change the names under **JSON Field Mappings**. The name of
the `departures` list is fixed.

### Timestamp Mode and ETA Mode

| Mode | Field | Use it if |
|---|---|---|
| Timestamp Mode (default) | `dep` | your server knows the departure time |
| ETA Mode | `eta` | your server knows only the minutes |

In both modes, the device counts down between two refreshes and hides departures below
**MIN DEPARTURE TIME**.

### Functions that are not available with MQTT

- Delays (orange minutes)
- Service alerts (infotext)
- Platform symbols with `ID:` (symbols for a platform value work)

## Home Assistant example

You need Home Assistant with the MQTT integration, and sensors that contain departures. Topics and
field names in this example are the ones shown above.

1. Add this to `configuration.yaml`. The binary sensor turns on when the device sends a request.

   ```yaml
   mqtt:
     binary_sensor:
       - name: "SpojBoard Request"
         unique_id: spojboard_request
         state_topic: "spojboard/request"
         payload_on: "request"
         off_delay: 2
   ```

2. Add a template sensor to `configuration.yaml`. Replace the three sensors and the attribute names
   with your own.

   ```yaml
   template:
     - trigger:
         - platform: time_pattern
           seconds: "/30"
       sensor:
         - name: "SpojBoard Departures"
           unique_id: spojboard_departures
           state: "{{ now().isoformat() }}"
           attributes:
             departures: >
               {% set ns = namespace(departures=[]) %}
               {% set sources = [
                 states.sensor.bus_12,
                 states.sensor.tram_a,
                 states.sensor.metro_green
               ] %}
               {% for source in sources if source.state not in ['unknown', 'unavailable'] %}
                 {% set ns.departures = ns.departures + [{
                   'line': source.attributes.route | string,
                   'dest': source.attributes.destination | string,
                   'dep': as_timestamp(source.attributes.departure_time) | int,
                   'plt': source.attributes.platform | default('', true) | string,
                   'ac': source.attributes.has_ac | default(false)
                 }] %}
               {% endfor %}
               {{ ns.departures }}
   ```

3. Restart Home Assistant.
4. Create an automation that publishes the departures when a request arrives.

   ```yaml
   alias: "SpojBoard: send departures"
   triggers:
     - trigger: state
       entity_id: binary_sensor.spojboard_request
       to: "on"
   actions:
     - action: mqtt.publish
       data:
         topic: spojboard/departures
         payload: >-
           {{ {'departures': state_attr('sensor.spojboard_departures', 'departures')} | to_json }}
   mode: single
   ```

5. Check both topics on a computer:

   ```bash
   mosquitto_sub -h 192.168.1.10 -u myuser -P mypassword -v -t 'spojboard/#'
   ```

   Each refresh must show `spojboard/request request` and then one line with the JSON message.

## Error messages

The device writes these messages to the [serial log](TROUBLESHOOTING.md#serial-log). You do not
need debug mode.

| Message | Cause |
|---|---|
| `MQTT: Error - No broker configured` | The broker address is empty |
| `MQTT: Error - Topics not configured` | One of the two topics is empty |
| `MQTT: Error - Field mappings incomplete` | The name of the line field or destination field is empty |
| `MQTT: Connection failed` | No connection in 5 seconds. Check address, port, user name and password |
| `MQTT: Publish failed` | The broker did not take the request |
| `MQTT: Response timeout` | No message on the response topic in 10 seconds, or the message is larger than 8 KB |
| `MQTT: Parse error` | The message is not valid JSON, or has no `departures`, or has no usable departure |
| `MQTT: Out of memory allocating buffers` | Not enough free memory for the message buffer |
