# TideLantern

A two-screen tide clock for your desk. The left screen shows the time, date and local weather. The right screen shows what the water is doing.

It runs on an ESP32 with two round 1.28 inch displays, and you set it up from your phone. There is no app to install and no account to create.

**[Install it from your browser](https://tikishark777.github.io/TideLantern/)**

## The clock faces

- **Living harbor:** the sky follows your sunrise, sunset and weather, the lighthouse sweeps at night, and the water rises with the tide
- **Tide dial:** the next twelve hours of tide wrap around the rim, with high and low water marked
- **Ship's clock:** a brass analog clock with a small tide hand that points to high or low
- **Simple:** large time, date, weather and the next tide

## What it shows

The right screen takes on the style of the clock face you choose.

Pick one view for the right screen, or tick several and let it rotate through them.

- **Harbor gauge:** the screen fills and empties with the tide, with the time left until high or low
- **Tide graph:** the next high or low and a curve with a NOW marker
- **Wind and sea:** wind, gusts, direction, wave height and sea temperature
- **Air and sea temperature**
- **Best low tides:** the three lowest daylight lows in the coming week, for beachcombing and tide pools
- **Moon and tides:** the moon phase, and whether bigger or smaller tides are on the way
- **Daylight:** first light, sunrise, sunset and last light
- **Barometer:** pressure, and whether it has risen or fallen over three hours
- **Go times:** you say what tide your beach walk or boat launch needs, and it counts down to the next daylight chance
- **Tide pool:** creatures appear as the water drops, with rarer ones on very low tides
- **Live tide:** what the station's sensor reads now, against the prediction (only some NOAA stations have one)

The right screen also interrupts itself for a few minutes at each turn of the tide, and around the biggest high and low of the week when the moon is new or full. With the Living harbor face, a whale passes in spring and autumn, fireworks go up on July 4 and New Year's Eve, and the boat is strung with lights in December. You can switch the surprises off.

Also:

- Water, boat, waves, stars and a crab that move (you can turn animation off)
- Full color, amber lantern or night red for both screens
- Feet or meters, 12 or 24 hour time, four date styles
- Night mode that dims or blanks both screens between times you choose
- Screen alignment, to straighten either picture by up to 10 degrees if a display sits crooked
- A setup password that is different on every clock, and an optional password for the settings page

## Where the tides come from

In U.S. waters, TideLantern uses NOAA predictions for the station you choose.

Outside NOAA coverage it can estimate tides from Open-Meteo's sea level model. These screens say **MODEL**. The model is coarse, so times and heights can be well off in inlets, estuaries and harbors, and its heights are measured from mean sea level, not from a chart datum. You can switch the estimate off on the Waterway tab.

The curve and the harbor gauge are smoothed between highs and lows. They are not a measured water level.

**TideLantern is not for navigation or safety decisions.** Check official tide tables and marine forecasts before you go out.

## Parts

| Part | Notes |
| --- | --- |
| [30-pin ESP32 dev board](https://www.amazon.com/dp/B0DF2YJSHN) | ESP-WROOM-32 |
| [Two GC9A01 round 1.28" displays](https://www.amazon.com/dp/B0B7TFRNN1) | 240 x 240, 7 pin |
| [30-pin ESP32 GPIO breakout board](https://www.amazon.com/dp/B0BNQ85GF3) | Screw terminals, so no soldering. Needed for the TikiShark case |
| Jumper wires or soldered leads | To connect the displays |
| USB cable | It has to carry data, not just power |

## Wiring

Both displays share the same SCL and SDA pins. Each has its own RES, DC and CS pins.

| Display pin | Left (clock) | Right (tides) |
| --- | --- | --- |
| GND | GND | GND |
| VCC | 3.3V | 3.3V |
| SCL | GPIO 18 | GPIO 18 (shared) |
| SDA | GPIO 23 | GPIO 23 (shared) |
| RES | GPIO 21 | GPIO 4 |
| DC | GPIO 17 (TX2) | GPIO 2 |
| CS | GPIO 16 (RX2) | GPIO 5 |

## The case (optional)

The software runs on the bare boards, so any housing will do. I designed the TikiShark clock case to hold them: one body with swappable faceplates, including a TideLantern plate. The plates come thin or thick, in one color or three, so pick whichever you like. [Get the case free on MakerWorld](https://makerworld.com/en/models/3955491-esp32-dual-display-desk-clock-swappable-faceplate).

![The TikiShark clock case with the TideLantern faceplate (render)](case.png)

The case needs the 30-pin screw-terminal breakout board, because its rails hold that board.

## Setting it up

1. Open the [install page](https://tikishark777.github.io/TideLantern/) in Chrome or Edge on a computer, plug in the ESP32 and press the install button.
2. The right screen shows a password. On your phone, join the Wi-Fi network **TideLantern-Setup** with it.
3. The setup page should open on its own. If it doesn't, go to `http://192.168.4.1`.
4. On the Wi-Fi tab, choose your home network and enter its password. Only 2.4 GHz networks work.
5. Put your phone back on your home Wi-Fi. The clock shows the settings address for 30 seconds. `http://tidelantern.local` works on many networks too.
6. On the Waterway tab, search for your harbor, check the tide station and press Save.

## If something goes wrong

- **The router was slow to come back after a power cut.** Nothing to do. The clock keeps trying.
- **You changed routers.** After about a minute offline the setup network comes back. Join it and pick the new network.
- **You forgot the page password.** Hold the BOOT button on the board for five seconds. In the TikiShark case, take off the rear panel first.
- **A screen looks tilted.** Use Screen alignment on the Screens tab.

## Updating an earlier version

Your waterway, Wi-Fi and display choices carry over, as long as you do not let the installer erase the device.

## Building from source

The project uses PlatformIO. `pio run -e esp32dev` builds it. Pushing to `main` builds the firmware, downloads the current NOAA station list and publishes the install page with GitHub Actions.

| Path | What it is |
| --- | --- |
| `src/main.cpp` | Hardware, Wi-Fi, downloads and the settings page server |
| `src/views.h` | Everything drawn on the screens |
| `src/model.h` | Settings, data and the tide and sun arithmetic |
| `src/band_canvas.h` | Flicker-free drawing |
| `include/web_ui.h` | The settings page |
| `web-installer/` | The public install page |

## Data and privacy

Tides come from [NOAA CO-OPS](https://tidesandcurrents.noaa.gov/), weather and marine forecasts from [Open-Meteo](https://open-meteo.com/), and place search from [OpenStreetMap](https://www.openstreetmap.org/copyright) (Nominatim). Your location is sent to those services to fetch the data. The downloads are encrypted but the servers' certificates are not checked. The settings page is meant for your home network, so don't expose it to the internet.

## More TikiShark clocks

See [github.com/Tikishark777](https://github.com/Tikishark777) for my clocks, with many more to come.

## Credits and license

Created by John Christensen ([@Tikishark777](https://github.com/Tikishark777)) and released under the [MIT license](LICENSE).

The wiring layout follows [SkyOrb by GulfCoastMaker](https://github.com/GulfCoastMaker/SkyOrb). The TikiShark clock case is my own design.
