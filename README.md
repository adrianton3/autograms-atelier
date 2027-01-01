Find autograms and reflexicons in Danish, Dutch, English, Esperanto, Finnish, French, German, Italian, Latin, Romanian, Russian, Spanish, Swedish and Turkish, or for any other list of numerals.

This was used to find the first documented reflexicons in Latin and Romanian.
A slightly modified (but hacky) version of this was used to find the first reflexicon in Swedish.

Those reflexicons were found with an earlier search that is not here anymore, only in the history of this repository. Going
through its whole search space would have taken hours, but a few heuristics made it run into solutions within seconds. The
searches that took its place always go through everything, so they also tell how many solutions there are:

+ the [ad hoc search](#ad-hoc-search) takes any list of numerals, and for most languages it needs less than a tenth of a
second. The [web version](#web-version) runs the same search in the browser

+ the [prepared searches](#prepared-searches) are made for one list of numerals at a time

Most of the numbers here are about reflexicons because they are more strict than autograms - there is no padding or "slack"
given by an intro/outro. For this reason reflexicons are not even guaranteed to exist for a given language.

All times were measured on a mobile-grade CPU from 2021 (AMD 5800H).

### Web version

The web version finds every autogram or reflexicon there is for the numerals and the text that you choose. It runs in
any current browser, without anything to install.

+ pick one of the languages from above, change its numerals or write your own list, as described
[below](#other-numerals)

+ pick one of the suggested texts for the start, before the last letter and the end of the sentence, or write your own

+ letters that appear nowhere else can be added as "one x", to find pangrams. If there are several ways to choose them then
only the first one is shown, together with the number of ways

It runs the [ad hoc search](#ad-hoc-search) from below, in JavaScript. The search is split into a few
thousand parts that are handed out to a pool of webworkers. The size of the pool can be changed, depending on what else the
computer is busy with.

To try it locally, run this and open http://127.0.0.1:8000

```
npm start
```

It only needs node, there are no packages to install. Any other web server works as well.

### Ad hoc search

This native version goes through the whole search space, so it finds every reflexicon that can be written with the
numerals of a language. It is ad hoc because it takes any list of numerals on the spot, nothing has to be prepared for it:

```
npm run build
./by-numeral/search.out <(node by-numeral/list.js romanian)
```

It only has to be built once. That takes g++, and a CPU with AVX2 instructions.

| language  | reflexicons | without fillers | seconds |
|-----------|------------:|----------------:|--------:|
| Danish    |         912 |               3 |    0.01 |
| Dutch     |           8 |               3 |    0.01 |
| English   |          14 |               3 |   0.007 |
| Esperanto |           1 |               1 |   0.003 |
| Finnish   |           2 |               1 |       8 |
| French    |        3802 |               4 |    0.03 |
| German    |        4242 |               1 |    0.06 |
| Italian   |           3 |               3 |   0.002 |
| Latin     |           3 |               3 |    0.03 |
| Romanian  |           1 |               1 |    0.04 |
| Russian   |          15 |               5 |    0.03 |
| Spanish   |           6 |               1 |     0.3 |
| Swedish   |          73 |               1 |    0.01 |
| Turkish   |        1852 |              10 |    0.03 |

A filler is a letter that is only there to be counted, like "one x". The times are for the complete search, with
16 threads.

#### How it works

Instead of choosing a count for one letter after another, it chooses how many entries there are, how many of them are like
"one x", and then the numerals of the others. Which letter gets which numeral follows from that: once all numerals are
chosen the letters in them can be counted, and the counts have to be exactly the chosen numerals.

It works a bit like solving a sudoku. Sorted from the highest to the lowest, every numeral has a place, and for every place
there is a lowest and a highest numeral that it can still have. Those tell how often each letter can appear, and that
tells again which numerals are possible. Only when nothing follows from that anymore it has to try something: all numerals
for one place, preferably one with few of them left.

#### Whole sentences

`|` is where the list of letters goes:

```
node by-numeral/list.js english > numerals.txt
./by-numeral/search.out numerals.txt "This sentence contains|and"
./by-numeral/search.out numerals.txt "This pangram contains|&" abcdefghijklmnopqrstuvwxyz
```

The second one also uses letters that are neither in the numerals nor in the rest of the sentence, for entries like
"one b". It doesn't matter which of them are used, so there is only one sentence for every number of them.

| sentence, with the whole alphabet | seconds |
|-----------------------------------|--------:|
| Danish: Denne sætning indeholder  |    0.05 |
| English: This pangram contains    |     0.1 |
| French: Cette phrase contient     |     0.1 |
| Italian: Questa frase contiene    |    0.02 |
| Romanian: Fraza aceasta include   |     1.4 |

#### Other numerals

Any other list of numerals can be searched as well. They go in a text file with one numeral per line, starting with 1, and
`@` where the letter goes:

```
one @
two @'s
three @'s
```

In some languages the ending depends on the letter that is counted, like "två i:n" but "två f" in Swedish. Then the
endings go in the file as well, with the letters that have them:

```
ett @
två @
tre @
@:n = abcdeghijkopqtuvwyzåäö
```

As soon as it is chosen how many letters of each ending are used, all the endings together are known, so for the rest of
the search they are the same as the text around the list.

It can only find counts that are in the list. If the numerals don't go high enough then reflexicons with larger counts
could be missed. For the languages where all letters have the same ending this tells whether that can happen, and up to
where to add more:

```
node tools/numerals.js
```

English and Italian stop a bit too early to be sure, but searching with longer lists didn't turn up any more reflexicons.

### Prepared searches

There are more complete searches, but each of them has to be prepared for one list of numerals that is known in advance: it is
compiled for a single language, with an order of its letters that took a while to find. They are slower, but they work in a
different way and find the same solutions, which makes them a good check for the ad hoc search. They pick the count of one
letter at a time.

| language  | bounds | tables | ad hoc |
|-----------|-------:|-------:|-------:|
| Danish    |   0.04 |    1.2 |   0.01 |
| English   |    0.1 |   0.05 |  0.007 |
| Esperanto |   0.03 |   0.04 |  0.003 |
| French    |    0.8 |    0.3 |   0.03 |
| German    |     11 |        |   0.06 |
| Italian   |   0.02 |   0.02 |  0.002 |
| Latin     |    3.5 |    2.5 |   0.03 |
| Romanian  |    0.7 |    0.2 |   0.04 |
| Russian   |     16 |     24 |   0.03 |
| Spanish   |    0.9 |    1.9 |    0.3 |
| Turkish   |    4.2 |    1.3 |   0.03 |

These are seconds, with 16 threads and including the time it takes to make the tables.

#### With bounds

```
node node-fast.js romanian && ./fast.out
```

+ a branch is dropped as soon as the numerals that are still to be chosen can't supply the letters that were
already promised, or would supply too many of them

+ the counts have to add up to the number of letters that are written, so a branch where they can't is dropped too

+ the lowest and highest count that each letter can have are worked out before searching

+ the last few letters are not searched, they are looked up in a table

+ all letters are processed at once using AVX2 instructions

How long it takes depends a lot on which letters go first. The tuner looks for good orders by changing them bit by bit
and estimating how large the search would get:

```
node tools/tune.js romanian
```

#### With tables

```
node node-tables.js romanian && ./tables.out
```

After choosing the counts of a few letters it is known how many of each of those letters the remaining numerals still
have to supply. All combinations that they are able to supply are listed in advance, in a table for every step of the
search, so recognizing a dead end takes a single lookup. The Sega Genesis version below works in a similar way.

Making the tables takes 1.1 seconds for Spanish, longer than its whole search with bounds. German is missing: with the
letter orders tried so far its tables would take many GB of memory.

It can also look for whole sentences:

```
node node-tables.js romanian "Fraza aceasta include|și" && ./tables.out
```

Every sentence is also tried with fillers: the solutions listed after `start 3` are the ones with 3 fillers added.

The order of the letters matters here as well, but the best orders are different, so it comes with its own tuner. This
one spends 60 seconds looking for a better order for the language that was compiled last:

```
./tables.out tune 60
```

#### Dutch, Finnish and Swedish

In these languages the ending depends on the letter that is counted: it is "twee a's" but "twee s'en" in Dutch, "två i:n"
but "två f" in Swedish, and "kaksi a:ta" but "kaksi n:ää" in Finnish. They have a search with bounds of their own, so that
it doesn't slow down the other languages:

```
node endings/build.js swedish && ./endings/search.out
```

It only finds reflexicons, not whole sentences. It takes 1.2 seconds for Dutch, 330 for Finnish and 0.4 for Swedish.

The Swedish reflexicon without fillers is the one that was already known, see below; now it is certain that it is the only one.

In Dutch only s and x get 'en here, as the [official advice](https://taaladvies.net/caoen-of-caos/) says. Some also write
f'en, l'en, m'en, n'en, r'en and z'en. That gives other reflexicons, and again three of them have no fillers: the ones that
[Bob Lucassen](https://unnecessarilycomplicatedblog.wordpress.com/2018/08/02/reflexicons/) found in 2018.

### Search trees

Open `trees.html` in a browser to see what the search with bounds goes through, drawn as a tree for every language. Every
fork is a choice for the count of a letter. The pink dots are the reflexicons without fillers and the purple ones those
with fillers. Below it there is a drawing of how wide each tree gets from level to level.

To draw them again:

```
node tools/trees.js
node endings/tree.js dutch
node endings/tree.js swedish
node endings/tree.js finnish
```

The last one takes about 6 minutes.

### Sega Genesis version

There are two cartridges for the Sega Genesis / Mega Drive, a console from 1988 with a 7.7 MHz processor and 64 KB of memory.
That is in the same range as what Lee Sallows could use when he looked for the first pangrams in 1983.

No Sega development kit is needed, only node, gcc and a gcc that compiles for the 68000 processor. On Ubuntu and its
relatives the compilers and the emulator can be installed with:

```
sudo apt install gcc gcc-m68k-linux-gnu blastem
```

This was built with version 13.3 of both compilers. It was only tried in the BlastEm emulator, not on a real console.

#### Any numerals

This cartridge gets no help from a PC. It runs the [ad hoc search](#ad-hoc-search), and everything that the search has to know
about the numerals is worked out by the console itself, in its own memory:

```
genesis/ad-hoc/build.sh && blastem genesis/build/ad-hoc.bin
```

The numerals of ten languages are included: Danish, English, Esperanto, French, German, Italian, Latin, Romanian, Spanish and
Turkish. They can be changed with the controller, or replaced with a list of your own, which is still there after the console was
switched off. The text around the list can be changed as well, and letters that appear nowhere else can be added to make a
pangram.

It always goes through everything, so it finds all the solutions there are for the numerals in the list:

| Search | Time | First solution |
|---|---:|---:|
| Italian reflexicons | 34 s | right away |
| Danish reflexicons | 32 s | 2 s |
| Esperanto reflexicons | 54 s | 16 s |
| French reflexicons | 99 s | right away |
| Turkish reflexicons | 2 min 50 s | right away |
| English reflexicons | 3 min 9 s | 53 s |
| German reflexicons | 16 min | 34 s |
| "This pangram lists ... and one z" | 1 h 9 min | 11 min |
| "This pangram contains ... & one z" | 1 h 15 min | 15 min |

These are the reflexicons without fillers, with them it takes longer. Latin needs about 40 minutes, Romanian about two hours and
Spanish many hours.

#### With tables

The other cartridge only looks for English pangrams, but much faster:

```
genesis/build.sh && blastem genesis/build/autograms.bin
```

There are five sentences to choose from and each takes 46 to 50 seconds to search. That is possible because most of the
work is done in advance: the cartridge holds about 900 KB of tables that tell what the numerals still to be chosen are
able to supply, so most dead ends are recognized with one or two lookups. To keep the tables small the counts are
limited, which makes it miss about 1% of all pangrams.

Two of the pangrams that both cartridges find are the first ones that Lee Sallows found with the Pangram Machine, built
for exactly this in 1983:

> This pangram lists four a's, one b, one c, two d's, twenty-nine e's, eight f's, three g's, five h's, eleven i's, one j, one k, three l's, two m's, twenty-two n's, fifteen o's, two p's, one q, seven r's, twenty-six s's, nineteen t's, four u's, five v's, nine w's, two x's, four y's and one z.

> This pangram contains four a's, one b, two c's, one d, thirty e's, six f's, five g's, seven h's, eleven i's, one j, one k, two l's, two m's, eighteen n's, fifteen o's, two p's, one q, five r's, twenty-seven s's, eighteen t's, two u's, seven v's, eight w's, two x's, three y's & one z.

### Web benchmark

`bench.html` is for comparing computers. It logs how long it takes to find all Romanian autograms that start with "Această frază
include", using all threads. It always goes through the whole search space, so the work is the same everywhere. That takes about 19
seconds on the CPU from above. Serve it in the same way as the [web version](#web-version).

### Autograms found by this project

#### Danish reflexicons

> To a'er, atten e'er, tre l'er, tre n'er, tre o'er, tretten r'er, elleve t'er, to v'er

> Tyve e'er, to f'er, to k'er, to m'er, tre n'er, seks o'er, femten r'er, tre s'er, tretten t'er, to v'er, to y'er

> Femogtyve e'er, fem f'er, to g'er, fire i'er, to k'er, tre m'er, fire n'er, seks o'er, nitten r'er, tre s'er, tretten t'er, to v'er, to y'er

#### Dutch reflexicons

> Drie d's, tweeëntwintig e's, twee f's, drie g's, tien i's, twee j's, negen n's, vijf r's, veertien s'en, tien t's, vier v's, zes w's, twee z's

> Vier a's, vier c's, drie d's, achttien e's, vier h's, acht i's, zeven n's, zeven r's, dertien s'en, zeven t's, acht v's, twee w's, vier z's

> Vijf a's, drie c's, vier d's, vijftien e's, zes f's, drie h's, twaalf i's, vijf j's, twee l's, vijf n's, zes r's, achttien s'en, zeven t's, acht v's, drie w's, vier z's

#### Esperanto reflexicon

> Du a-oj, ok d-oj, sep e-oj, du i-oj, dek kvar j-oj, ses k-oj, dek ses o-oj, du p-oj, tri r-oj, ok s-oj, du t-oj, ses u-oj, du v-oj

#### Finnish reflexicon

> Seitsemäntoista a:ta, kuusi d:tä, yhdeksäntoista e:tä, kuusi h:ta, kahdeksantoista i:tä, kolme j:tä, kaksikymmentäviisi k:ta, kuusi l:ää, neljätoista m:ää, neljätoista n:ää, yhdeksän o:ta, kaksikymmentäkolme s:ää, kolmekymmentä t:tä, seitsemän u:ta, kaksi v:tä, yhdeksän y:tä, kaksikymmentäyhdeksän ä:tä

#### German reflexicon

> Drei b, drei c, vier d, sechzehn e, fünf f, fünf h, zehn i, sieben n, sieben r, sechs s, drei ü, vier v, zwei w, vier z

#### Latin reflexicon

> Quattuor a, sex c, quattuor d, quindecim e, quinque i, sex m, tres n, octo o, tres p, septem q, septem r, octo s, quattuordecim t, decem u, tres x

#### Romanian reflexicons/autograms

> Trei a-uri, nouă ă-uri, douăsprezece c-uri, douăsprezece d-uri, douăzeci și trei de e-uri, treizeci și unu de i-uri, cinci n-uri, douăsprezece o-uri, opt p-uri, douăzeci și două de r-uri, cinci s-uri, șapte ș-uri, opt t-uri, douăzeci și șase de u-uri, opt z-uri

> Opt a-uri, patru ă-uri, un â, un b, zece c-uri, opt d-uri, douăzeci și șase de e-uri, un f, un g, un h, douăzeci și patru de i-uri, un î, un j, un k, un l, un m, optsprezece n-uri, opt o-uri, treisprezece p-uri, un q, douăzeci și patru de r-uri, șase s-uri, șapte ș-uri, unsprezece t-uri, un ț, patruzeci de u-uri, un v, un w, un x, un y, zece z-uri

> Această frază include șapte a-uri, douăsprezece ă-uri, treisprezece c-uri, douăsprezece d-uri, treizeci și șase de e-uri, două f-uri, treizeci și trei de i-uri, două l-uri, șapte n-uri, unsprezece o-uri, nouă p-uri, douăzeci și nouă de r-uri, opt s-uri, nouă ș-uri, zece t-uri, treizeci și unu de u-uri și douăsprezece z-uri.

The first Romanian reflexicon that this project found doesn't have "de" after the numbers from 20 on. The grammar of the
Romanian Academy asks for it, [quoted here](https://diacritica.wordpress.com/2011/02/09/regula-zilei-20-ani-20-de-ani/):

> Șapte a-uri, patru ă-uri, zece c-uri, trei d-uri, șaisprezece e-uri, treizeci și unu i-uri, cinci n-uri, cinci o-uri, șase p-uri, douăzeci și trei r-uri, patru s-uri, opt ș-uri, nouă t-uri, douăzeci și trei u-uri, șase z-uri

#### Russian reflexicons

> Пять п, пять т, пять ь, пять я

> Шесть е, шесть с, шесть т, шесть ш, шесть ь

> Восемь а, семь в, восемь д, десять е, пять и, пять м, три н, три о, четыре п, шесть р, семь с, тринадцать т, три ц, два ч, два ш, два ы, двенадцать ь, пять я

#### Spanish reflexicon

> Diecinueve letras a, diez letras c, diez letras d, treinta y ocho letras e, dos letras h, veinte letras i, diecisiete letras l, diez letras n, nueve letras o, diecinueve letras r, veintidós letras s, veinticinco letras t, cinco letras u, siete letras v, dos letras y, cuatro letras z

#### Swedish reflexicon

> Tre a:n, åtta e:n, fem f, två i:n, fyra m, tio n, tre o:n, fem r, två s, tretton t:n, fem v:n, två x, två y:n, sex å:n

#### Turkish reflexicons

> Üç ç, üç ü

> Altı a, iki d, altı ı, dokuz i, altı k, altı l, iki o, altı t, iki u, iki z

### Future plans and endeavors

+ run benchmarks on a raspberry pi

+ try and fit this algorithm on an arduino uno; this would have hardware at more or less the
same computational power as a "typical" computer in the early 80s when Lee Sallows published his first results on autograms

+ use the GPU instead of threads; the prefixes would have to be embedded in one or more textures;
the logic on the GPU would be simpler and would explore more 'unpromising' space but the number of execution
units are much higher than on a CPU
