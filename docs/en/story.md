# The story of CDJ-200U

*[Italiano](../it/story.md)*

I worked on the CDJ-200 for a simple reason: it is the only model I have.

In the last few years I had stopped using CDs, and it just sat there. I always thought it would be nice to give a second life to this hardware, which has already played its part in history. With today's tools I could finally let myself go, and add everything I had always wanted, within the limits of what the hardware can do.

There was one problem to solve: it only plays CDs. My music lives on a USB stick prepared with rekordbox, with its playlists, its hot cues and its beat grids. I wanted to use that stick on the player I already had.

## The rules I gave myself

A CDJ-200 is not worth much today. That is good news if you want to buy one, but it changes how you design a modification. It makes no sense to spend more on the upgrade than on the player. It makes even less sense to ruin a piece of equipment that will not be made again. So I started from what I did *not* want to do.

- **I did not want to lose the CD.** I did not want to gut the player and put something else inside the same box. It had to stay a CDJ-200 that can also read USB.
- **I did not want to solder inside it.** On the main board there is a small four-pin connector, meant for the people who designed the player. If the board is powered from outside, you plug in a cable and that is all.
- **I did not want a one-way trip.** Unplug the cable, put the original firmware back, and the player is what it was. In a few years somebody may care about having an original one. That somebody may be me.
- **And it had to be cheap.** One small RP2350 board, a connector, some wire: the parts had to stay under 20 euros.

This is also where I wanted the project to be different. The usual ways to modernise an old player are to replace what is inside, or to turn it into a controller for a computer. I wanted the opposite: to touch as little as possible, and let the player keep doing its job.

## The idea that decided everything

The first contact with the real player was on 14 December 2026: the board said hello, the player answered, and text I had chosen appeared on its display.

The next day the same small serial connector was carrying audio at the speed of a CD. Only just: it can carry about 4% more than a CD needs. That narrow margin explains half of the trouble that came later.

At that point the board could already read a stick and decode the music, but the player did not know what to do with it. There were two roads. One was to rewrite the player's functions one at a time: play, cue, loop, search. The other was stranger: **make the player believe there is a CD inside**.

I took the second one, all the way. The board builds a disc that does not exist, with its tracks and its times. When the firmware asks for a point on the disc, it is the board that answers instead of the laser. From there on, everything is Pioneer's own work: the cue, the loops, the tempo, Master Tempo, JET, ZIP and WAH. That is why it still feels like a CDJ-200.

## What was hard

The first time it "played", the time was running on the display and noise was coming out of the speakers. The bytes were in the wrong order.

Then there was music, but with holes in it. Every fifteen, twenty, forty seconds, a jump. They had many causes, one hidden behind the other. Compressing the audio looked like the obvious way out, but the first attempt made the whole player slow: the display, the jog wheel, everything. I threw it away and went back. It worked later, done in a completely different way, and then the pitch could return where it belonged, in the player's own sound processor.

The nastiest fault appeared only on a player that had just been switched on and had not played a CD yet. Every time I tested after playing a disc, it was perfect. A setting that the CD normally puts in place was still at its power-on value. Since then I have had one more rule: always test from a cold start, with no CD inside.

The last part was the one I cared about most, because it is what you feel under your hands: hot cues that start at once and bring you back to where you were, the brake and the scratch in VINYL mode, the music that goes on if somebody pulls the stick out.

## The name

I called it **CDJ-200U**. The U stands for *USB*, *Unlocked*, *Ultimate*, or *"Uat"ever you want*.

The logo comes from the same idea: a J that completes itself and becomes a U.

## Where we are

v1.00 is the version that ran on my own player, plus a last fix that has been checked only in simulation so far. v1.01 came right after it, with the corrections and the functions I still wanted, and for now it has been tried only in simulation. Neither is perfect. The [known issues](known-issues.md) are all written down.

I am publishing everything, source included, because there are many CDJ-200s sitting on shelves that could still play. If you try it, tell me how it went. If you improve it, even better. I only ask you to mention where it started.

This hardware has already made history once. I like to think it is not finished yet.

**Andrea Casanova**
