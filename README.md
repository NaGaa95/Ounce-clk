<p align="center">
  <img src="logo.png" alt="Ounce-clk" width="320">
</p>

Set the CPU, GPU and memory clocks of your Nintendo Switch 2 for each game. It's a [kaiHEN](https://github.com/ouncebrew/kaihen) plugin with an [Ultrahand](https://github.com/ppkantorski/Ultrahand-Overlay) overlay, based on [sys-clk](https://github.com/retronx-team/sys-clk).

| Game profile | Governor | Settings | Fan curve |
|:------------:|:--------:|:--------:|:---------:|
| <img src="images/profile.png" alt="Game profile" width="180"> | <img src="images/governor.png" alt="Governor" width="180"> | <img src="images/settings.png" alt="Settings" width="180"> | <img src="images/fan-curve.png" alt="Fan curve" width="180"> |

## Features

- Clock profiles for each game: docked, handheld and charging
- Temporary overrides
- CPU and GPU governor, Auto CPU Boost, higher CPU clock in boost mode
- Fan profiles or your own curve, also for each game
- Shows clocks, loads, voltages, temperatures, fan speed and battery power

## Installation

You need [kaiHEN](https://github.com/ouncebrew/kaihen) 1.0.0 or later and [Ultrahand](https://github.com/ppkantorski/Ultrahand-Overlay) 2.7.0 or later.

1. Copy the `kaihen`, `switch` and `config` folders to your SD card.
2. Reload kaiHEN.

It looks for a new version every 12 hours. An arrow next to the title means that there is one, press `X` in the main menu to install it.

> [!WARNING]
> Don't use it together with another plugin that changes the clocks.

## Clocks

| MHz    | Handheld | Docked | Highest |
|--------|:--------:|:------:|:-------:|
| CPU    | 1100     | 998    | 1702    |
| GPU    | 561      | 1007   | 1389    |
| Memory | 2133     | 3200   | 3750    |

On battery, the console halves the CPU and GPU speed above 561 MHz GPU or 2133 MHz memory, so these are the highest clocks for handheld. With a charger or docked you can use all of them.

## Files

In `/config/Ounce-clk`:

- `config.ini` has all settings and profiles. `config.ini.template` explains them.
- An empty `log.flag` turns on `log.txt`.

## Building

You need devkitA64 with libounce, and the portlibs `switch-curl` and `switch-zlib`. `./build.sh` puts everything into `dist`.

## License

[GPL-2.0](LICENSE). Based on [sys-clk](https://github.com/retronx-team/sys-clk). Uses [libultrahand](https://github.com/ppkantorski/libultrahand) (GPL-2.0) and [libkaihen](https://github.com/ouncebrew/kaihen) (ISC).
