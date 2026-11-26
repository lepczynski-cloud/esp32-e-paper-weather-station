# Gallery photo sources and licensing

The ten gallery images are **not AI-generated** and are **not original drawings**.
They are real photos selected from Unsplash and processed during the Cloudflare
Pages build into a 792 × 272 high-contrast monochrome image using
Floyd–Steinberg error diffusion. The source photos are not stored in Git.
Each photo is under the [Unsplash License](https://unsplash.com/license),
which allows downloading, modification and distribution, including commercial
use, subject to the license's restrictions. The **photo assets are not CC0**
and the photographers retain copyright. The project is not an Unsplash clone.

| Gallery image | Photographer | Free-use source |
| --- | --- | --- |
| Hacker After Dark | Muhamed Alaa | [Photo](https://unsplash.com/photos/man-in-hoodie-working-on-laptop-in-dark-room-S8oQZrUf-hc) |
| Electric Guitar | Mikkel Bech | [Photo](https://unsplash.com/photos/closeup-photography-of-electric-guitar-OwMIhcZu_X8) |
| The Colosseum | Mathew Schwartz | [Photo](https://unsplash.com/photos/coliseum-italy-s87bBFZviAU) |
| Neon Tokyo | Gene Brutty | [Photo](https://unsplash.com/photos/a-crosswalk-in-front-of-a-building-at-night-r0qyJOiPfgA) |
| Mount Fuji | Bryan Heng | [Photo](https://unsplash.com/photos/mount-fuji-reflecting-in-lake-kawaguchi-KAeQFByCzDs) |
| Planet Earth | Javier Miranda | [Photo](https://unsplash.com/photos/a-view-of-the-earth-from-space-Jn2EaLLYZfY) |
| Monochrome Cat | Ruben Mavarez | [Photo](https://unsplash.com/photos/a-black-and-white-close-up-of-a-cat-Z6Z5m6cvwzY) |
| Pacific Lighthouse | Venti Views | [Photo](https://unsplash.com/photos/lighthouse-silhouetted-against-a-vibrant-sunset-over-the-ocean-pG3-eYjiJCE) |
| Racing Machines | Matys Ouvrard | [Photo](https://unsplash.com/photos/formula-1-race-cars-speeding-around-a-track-KJuB7nTF58k) |
| Moon & Earth | NASA | [Photo](https://unsplash.com/photos/the-moon-and-a-sliver-of-earth-in-space-TFEQaoQNcLg) |

`assets/gallery_sources.json` is the machine-readable inventory used by
`scripts/prepare_gallery.py`. Download failures **stop the build** instead of
silently substituting a different photograph. You can replace an entry with
another photo whose license you have checked.
