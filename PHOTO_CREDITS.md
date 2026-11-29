# Gallery photo sources and licensing

The default gallery is generated at build time from nine photographs under the
[Unsplash License](https://unsplash.com/license) and one public-domain
photograph from the Library of Congress collection. The repository stores URLs
and metadata, not copies of the source photographs.

The Unsplash License permits free use and modification and does not require
attribution. Credits are retained here voluntarily for transparency. The first
image is public domain with no known copyright restrictions according to its
Wikimedia Commons and Library of Congress source record.

| Gallery image | Creator/source | Terms | Source |
| --- | --- | --- | --- |
| Vintage Mainframe Room | Warren K. Leffler / U.S. News & World Report Collection | Public domain, no known restrictions | [Wikimedia Commons](https://commons.wikimedia.org/wiki/File:Dept_of_Agriculture_Computer_Room.jpg) |
| Electric Guitar | Mikkel Bech | Unsplash License | [Photo](https://unsplash.com/photos/closeup-photography-of-electric-guitar-OwMIhcZu_X8) |
| The Colosseum | Mathew Schwartz | Unsplash License | [Photo](https://unsplash.com/photos/coliseum-italy-s87bBFZviAU) |
| Neon Tokyo | Gene Brutty | Unsplash License | [Photo](https://unsplash.com/photos/a-crosswalk-in-front-of-a-building-at-night-r0qyJOiPfgA) |
| Mount Fuji | Bryan Heng | Unsplash License | [Photo](https://unsplash.com/photos/mount-fuji-reflecting-in-lake-kawaguchi-KAeQFByCzDs) |
| Planet Earth | Javier Miranda | Unsplash License | [Photo](https://unsplash.com/photos/a-view-of-the-earth-from-space-Jn2EaLLYZfY) |
| Monochrome Cat | Ruben Mavarez | Unsplash License | [Photo](https://unsplash.com/photos/a-black-and-white-close-up-of-a-cat-Z6Z5m6cvwzY) |
| Pacific Lighthouse | Venti Views | Unsplash License | [Photo](https://unsplash.com/photos/lighthouse-silhouetted-against-a-vibrant-sunset-over-the-ocean-pG3-eYjiJCE) |
| Racing Machines | Matys Ouvrard | Unsplash License | [Photo](https://unsplash.com/photos/formula-1-race-cars-speeding-around-a-track-KJuB7nTF58k) |
| Moon & Earth | NASA | Unsplash License | [Photo](https://unsplash.com/photos/the-moon-and-a-sliver-of-earth-in-space-TFEQaoQNcLg) |

`scripts/prepare_gallery.py` downloads these sources and creates 792 x 272,
1-bit EPD frames plus website previews. A failed or changed source stops the
build rather than silently substituting another image.
