# Troubleshooting

## The launcher says "Game data missing"

The cars and tracks are not imported yet. See *Game data*.

## The game does not start, or closes right away

1. Open **Logs** and select the newest session.
2. Look at the **Errors** and **Console** tabs.
3. Press **Export report** to keep the details.

## The launcher says "The game is not installed yet"

Run `bin/rr3-install /path/to/real-racing-3-14-0-1.apk` (see *Installing the game*).

## Buttons in Careers are greyed out

Careers cannot be switched, created, imported or restored while the game is running. Point at a button
to see why it is unavailable.

## Menus are slower than races

This is expected. See *Playing*, under *What to expect*.

## There is no sound

Check **Settings**, under **Audio**, for the volume and mute. Then check your system's output device.

## Starting the launcher again does not open a second window

Only one launcher runs at a time. Starting it again brings the open window to the front.

## The menu entry stopped working after moving the folder

Run `bin/rr3-install --menu`.

## Starting completely fresh

Open **Careers** and press **New career**. You get a career from zero and keep your others.

> **Important** To remove everything of yours, close the launcher and delete `var/lib/saves`, `var/log`
> and `etc`. The game data in `var/lib/android` can stay.
