# Copy, make our own, or license?

3 December 2026. From a short web search, not legal advice. Confirm owners before approaching
anyone, and have a lawyer look before launch.

## The three choices

| Choice | Needs permission | Verdict |
| --- | --- | --- |
| Copy a game: same characters, maze, look or name | Yes | **Don't.** This is infringement, even with our own code. |
| Our own game in the same style | No, if it really is our own | **Do this now.** |
| The real game, licensed | Yes, from its owner | Worth asking for a few, in parallel. |

Rules and ideas ("run round a maze, avoid enemies") can generally be reused. The expression
cannot: characters, art, sound, level layouts, overall look, and the name as a trademark. Courts
have stopped close copies:

- [Atari v. North American Philips (1982)](https://www.wikipedia.org/wiki/Atari,_Inc._v._North_American_Philips_Consumer_Electronics_Corp.):
  a maze game too close to Pac-Man was barred, mainly over its characters.
- [Tetris Holding v. Xio (2012)](https://en.wikipedia.org/wiki/Tetris_Holding,_LLC_v._Xio_Interactive,_Inc.):
  a Tetris clone with its own code was found to infringe by its look.

Many people publish copies anyway. That does not make it allowed, and a game with money or tokens
in it is more likely to be noticed.

**Note:** the original brief said not to recreate arcade games or make look-alikes. Our own game
changes that, so agree it with the client.

## Which real games might be easiest to license

The ranking is a judgement, not a promise. Nobody has been contacted and no prices are known.

| Try | Games | Owner | Why |
| --- | --- | --- | --- |
| First | Asteroids, Centipede, Missile Command | Atari | Has a [public licensing page](https://atari.com/pages/licensing), licenses these titles now ([example](https://businesswire.com/news/home/20250826081788/en/Atari-Announces-Strategic-I)), and has [worked with a blockchain game company](https://www.proactiveinvestors.com.au/companies/news/925855/animoca-brands-expands-partnership-with-atari-to-include-classic-arcade-games-925855.html) before |
| Small owners | Not in our 20: some Exidy games, Gridlee, Robby Roto | Individuals or small holders | Already free for non-commercial use ([Gridlee](https://www.mamedev.org/roms/gridlee/), [Circus](https://www.mamedev.org/roms/circus)), so worth asking for commercial use. Little known. |
| Unknown | Bomb Jack | [Koei Tecmo](https://www.gamesasylum.com/2026/01/23/arcade-archives-2-bomb-jack-twin-review/) | A large company that still sells it |
| Unknown | BurgerTime | [G-mode, per a fan wiki](https://videogamehistory.fandom.com/wiki/Burgertime) | Owner needs confirming |
| Unknown | Joust, Defender | [Warner Bros.](https://kotaku.com/these-midway-games-are-now-warner-bros-games-452584241) | Large company |
| Unknown | Q*bert | Not confirmed | Owner needs finding |
| Hard (expected) | Pac-Man, Galaga, Galaxian, Dig Dug, Mappy, Rally-X | Bandai Namco | Famous, actively sold |
| Hard (expected) | Frogger, Track & Field / Space Invaders / 1942 | Konami / Taito / Capcom | Same |
| Hardest (expected) | Donkey Kong / Tetris | Nintendo / The Tetris Company | Known for strict protection |

**Suggested first request:** Asteroids, from Atari. It needs only buttons and one ROM zip.

A licence has to cover use of the ROM files **inside another game**, on your platforms, and say
whether tokens or payments are allowed.

## Games with a free license

**Old arcade originals:** none was found that may be used in a commercial game.

- [MAME's free list](https://www.mamedev.org/roms/) has 28 games (15 by Exidy, 8 by Video Klein,
  and Robby Roto, Super Tank, Looping, Gridlee, Alien Arena). They are for **non-commercial use
  only**, and the page says putting them with software or in a cabinet needs the owners'
  permission. So they cannot go in HODL without a separate agreement.
- Two owners to ask, if wanted: [Robby Roto](https://www.mamedev.org/roms/robby/) was released by
  Jamie Fenton; [Gridlee](https://www.mamedev.org/roms/gridlee/) by Videa's three founders.

**Modern arcade-style games:** [crisp-game-lib-games](https://github.com/abagames/crisp-game-lib-games)
by ABA Games is under the MIT license, which allows commercial use if the copyright notice goes
with it. It holds about 100 or more very small games (for example Balloon, Catapult, Bomb Up).

- They are not classics, and they are simpler than the 20 on the list.
- They are JavaScript web games. None has been tried here; each would need converting to run on
  a cabinet.
- Check each one picked for resemblance to a known game. The license says nothing separate about
  sounds and music.

## Our own first game: Vault Run (working name)

A maze game built for HODL's theme, with its own rules and art (`games/vaultrun/`):

- Pick up coins, then carry them to the vault to bank them.
- The more you carry, the slower you are and the more a load is worth.
- Bears hunt you. Get caught and what you carry goes back on the floor.
- A diamond freezes the bears for a few seconds.

The name has not been checked against existing games or trademarks, and the art is a first draft.
