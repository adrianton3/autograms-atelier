Find autograms and reflexicons in Danish, English, Esperanto, French, German, Italian, Latin, Romanian, Russian, Spanish and Turkish, and reflexicons in Dutch, Finnish and Swedish.

This was used to find the first documented reflexicons in Latin and Romanian.
A slightly modified (but hacky) version of this was used to find the first reflexicon in Swedish.

The algorithms is exhaustive and it would take hours to completely explore the search space,
but due to a few heuristics the search space is traversed in such a way that solutions are found in at most a few seconds. The single-threaded native version finds a (the only) reflexicon in Romanian in a bit over 9 seconds
on a mobile-grade CPU from 2021 (AMD 5800H). The multi-threaded version finds the same reflexicon in just under 1 second. Romanian was used as the main benchmark since out of all tested languages it has the longest numerals and there are 15 letters used by them. This is a lot compared to say, Italian with its much shorter numerals, no 'decoration' around letters in the plural and use of only 13 letters in its numerals. The 3 Italian reflexicons are found in 0.06 seconds by comparison (when run on multiple threads). Reflexicons were favored when choosing a benchmark because they are more strict than autograms - there is no padding or "slack" given by an intro/outro. For this reason reflexicons are not even guaranteed to exist for a given language.

### Web version

The web version runs just fine in Chrome and Firefox. It spawns a pool of webworkers and dispatches
searches starting with carefully chosen prefixes. The pool size is configurable at runtime - the user can
allocate more or less depending on other tasks the computer might be engaged with.

https://adrianton3.github.io/autograms

### Native version

The binary version was written mainly to see how fast it can be compared to the web one.
Numeral signatures, search spans and other data used to direct the search is computed using the same logic
as in the web version (this time using node) and from this a cpp file is generated which is then fed to a c++ compiler. The same data could be obtained entirely at compile-time in c++ with `constexpr` and friends but the
JavaScript logic was already tried and tested and works just fine.

### Complete search

There is also a second native version that goes through the whole search space, so it finds every reflexicon
that can be written with the numerals of a language:

```
node node-fast.js romanian && ./fast.out
```

It still picks the count of one letter at a time, but

+ a branch is dropped as soon as the numerals that are still to be chosen can't supply the letters that were
already promised, or would supply too many of them

+ the counts have to add up to the number of letters that are written, so a branch where they can't is dropped too

+ the lowest and highest count that each letter can have are worked out before searching

+ the last few letters are not searched, they are looked up in a table

+ all letters are processed at once using AVX2 instructions, so it needs a CPU that has them

| language  | reflexicons | without fillers | seconds |
|-----------|------------:|----------------:|--------:|
| Danish    |         912 |               3 |    0.04 |
| English   |          14 |               3 |     0.1 |
| Esperanto |           1 |               1 |    0.03 |
| French    |        3802 |               4 |     0.8 |
| German    |        4242 |               1 |      11 |
| Italian   |           3 |               3 |    0.02 |
| Latin     |           3 |               3 |     3.5 |
| Romanian  |           1 |               1 |     0.5 |
| Russian   |          15 |               5 |      16 |
| Spanish   |           6 |               1 |     0.9 |
| Turkish   |        1852 |              10 |     4.2 |

A filler is a letter that is only there to be counted, like "one x". The times are for the complete search, on
the same CPU as above and with 16 threads.

The web version and the first native version take a long time to get to a Spanish solution, so use one of the complete
searches for it.

If the numerals of a language don't go high enough then reflexicons with larger counts could be missed. This tells
whether that can happen, and up to where to add more:

```
node tools/numerals.js
```

English and Italian stop a bit too early to be sure, but searching with longer lists didn't turn up any more reflexicons.

How long it takes depends a lot on which letters go first. The tuner looks for good orders by changing them bit by bit
and estimating how large the search would get:

```
node tools/tune.js romanian
```

### Complete search with tables

This one also finds everything, and for about half of the languages it is faster:

```
node node-tables.js romanian && ./tables.out
```

After choosing the counts of a few letters it is known how many of each of those letters the remaining numerals still
have to supply. All combinations that they are able to supply are listed in advance, in a table for every step of the
search, so recognizing a dead end takes a single lookup. The Sega Genesis version below works in a similar way.

| language  | complete search | with tables |
|-----------|----------------:|------------:|
| Danish    |            0.04 |         1.2 |
| English   |             0.1 |        0.05 |
| Esperanto |            0.03 |        0.04 |
| French    |             0.8 |         0.3 |
| Italian   |            0.02 |        0.02 |
| Latin     |             3.5 |         2.5 |
| Romanian  |             0.5 |         0.2 |
| Russian   |              16 |          24 |
| Spanish   |             0.9 |         1.9 |
| Turkish   |             4.2 |         1.3 |

These are seconds, on the same CPU and including the time it takes to make the tables. Making them
takes 1.1 seconds for Spanish, longer than its whole complete search. German is missing: with the letter orders tried so far
its tables would take many GB of memory, so use the complete search from above for it.

It can also look for whole sentences; `|` is where the list of letters goes:

```
node node-tables.js romanian "Fraza aceasta include|și" && ./tables.out
```

Every sentence is also tried with fillers: the solutions listed after `start 3` are the ones with 3 fillers added.

The order of the letters matters here as well, but the best orders are different, so it comes with its own tuner. This
one spends 60 seconds looking for a better order for the language that was compiled last:

```
./tables.out tune 60
```

### Complete search for any list of numerals

The two searches above need a good letter order, and finding one takes longer than the search itself. This one doesn't
need any preparation. It is compiled once and reads the numerals from a text file with one numeral per line, starting
with 1, and `@` where the letter goes:

```
g++ by-numeral/search.cpp -o by-numeral/search.out -std=c++23 -O3 -march=native -pthread
./by-numeral/search.out numerals.txt
```

The languages from above can be searched as well:

```
./by-numeral/search.out <(node by-numeral/list.js romanian)
```

Instead of choosing a count for one letter after another, it chooses how many entries there are, how many of them are like
"one x", and then the numerals of the others. Which letter gets which numeral follows from that: once all numerals are
chosen the letters in them can be counted, and the counts have to be exactly the chosen numerals.

It works a bit like solving a sudoku. Sorted from the highest to the lowest, every numeral has a place, and for every place
there is a lowest and a highest numeral that it can still have. Those tell how often each letter can appear, and that
tells again which numerals are possible. Only when nothing follows from that anymore it has to try something: all numerals
for one place, preferably one with few of them left.

| language  | best of the two above | by numeral |
|-----------|----------------------:|-----------:|
| Danish    |                  0.04 |       0.01 |
| English   |                  0.05 |      0.007 |
| Esperanto |                  0.03 |      0.003 |
| French    |                   0.3 |       0.03 |
| German    |                    11 |       0.06 |
| Italian   |                  0.02 |      0.002 |
| Latin     |                   2.5 |       0.03 |
| Romanian  |                   0.2 |       0.04 |
| Russian   |                    16 |       0.03 |
| Spanish   |                   0.9 |        0.3 |
| Turkish   |                   1.3 |       0.03 |

These are seconds, on the same CPU and with 16 threads. It can only find counts that are in the file.

Whole sentences work as well; `|` is where the list of letters goes:

```
./by-numeral/search.out numerals.txt "This sentence contains|and"
./by-numeral/search.out numerals.txt "This pangram contains|&" abcdefghijklmnopqrstuvwxyz
```

The second one also uses letters that are neither in the numerals nor in the rest of the sentence, for entries like
"one b". It doesn't matter which of them are used, so there is only one sentence for every number of them.

| sentence, with the whole alphabet | with tables | by numeral |
|-----------------------------------|------------:|-----------:|
| Danish: Denne sætning indeholder  |          10 |       0.05 |
| English: This pangram contains    |         0.4 |        0.1 |
| French: Cette phrase contient     |         2.1 |        0.1 |
| Italian: Questa frase contiene    |         0.1 |       0.02 |
| Romanian: Fraza aceasta include   |         3.7 |        1.1 |

In some languages the ending depends on the letter that is counted, like "två i:n" but "två f" in Swedish. Then the
endings go in the file as well, with the letters that have them:

```
ett @
två @
tre @
@:n = abcdeghijkopqtuvwyzåäö
```

As soon as it is chosen how many letters of each ending are used, all the endings together are known, so for the rest of
the search they are the same as the text around the list. The numerals of Dutch, Finnish and Swedish can be searched like
those of the other languages, `node by-numeral/list.js finnish` prints them.

### Dutch, Finnish and Swedish

In these languages the ending depends on the letter that is counted: it is "twee a's" but "twee s'en" in Dutch, "två i:n"
but "två f" in Swedish, and "kaksi a:ta" but "kaksi n:ää" in Finnish. Besides the search from above they have a complete search of their own, so that
it doesn't slow down the other languages:

```
node endings/build.js swedish && ./endings/search.out
```

It works like the first complete search but it only finds reflexicons, not whole sentences.

| language | reflexicons | without fillers | seconds | by numeral |
|----------|------------:|----------------:|--------:|-----------:|
| Dutch    |           8 |               3 |     1.2 |       0.01 |
| Finnish  |           2 |               1 |     330 |          8 |
| Swedish  |          73 |               1 |     0.4 |       0.01 |

The Swedish one without fillers is the one that was already known, see below; now it is certain that it is the only one.

In Dutch only s and x get 'en here, as the [official advice](https://taaladvies.net/caoen-of-caos/) says. Some also write
f'en, l'en, m'en, n'en, r'en and z'en. That gives other reflexicons, and again three of them have no fillers: the ones that
[Bob Lucassen](https://unnecessarilycomplicatedblog.wordpress.com/2018/08/02/reflexicons/) found in 2018.

### Search trees

Open `trees.html` in a browser to see what the complete search goes through, drawn as a tree for every language. Every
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

English pangrams can also be searched for on a Sega Genesis / Mega Drive, a console from 1988 with a 7.7 MHz processor:

```
genesis/build.sh && blastem genesis/build/autograms.bin
```

No Sega development kit is needed, only node, gcc and a gcc that compiles for the 68000 processor. On Ubuntu and its
relatives the compilers and the emulator can be installed with:

```
sudo apt install gcc gcc-m68k-linux-gnu blastem
```

This was built with version 13.3 of both compilers. It was only tried in the BlastEm emulator, not on a real console.

There are five sentences to choose from and each takes 46 to 50 seconds to search. That is possible because most of the
work is done in advance: the cartridge holds about 900 KB of tables that tell what the numerals still to be chosen are
able to supply, so most dead ends are recognized with one or two lookups. To keep the tables small the counts are
limited, which makes it miss about 1% of all pangrams.

Two of the pangrams it finds are the first ones that Lee Sallows found with the Pangram Machine, built
for exactly this in 1983:

> This pangram lists four a's, one b, one c, two d's, twenty-nine e's, eight f's, three g's, five h's, eleven i's, one j, one k, three l's, two m's, twenty-two n's, fifteen o's, two p's, one q, seven r's, twenty-six s's, nineteen t's, four u's, five v's, nine w's, two x's, four y's and one z.

> This pangram contains four a's, one b, two c's, one d, thirty e's, six f's, five g's, seven h's, eleven i's, one j, one k, two l's, two m's, eighteen n's, fifteen o's, two p's, one q, five r's, twenty-seven s's, eighteen t's, two u's, seven v's, eight w's, two x's, three y's & one z.

### Web benchmark

There is also a more static page that just logs the time it takes to find the Romanian reflexicon.
This is used only for benchmarking reasons. Romanian was chosen as its first reflexicon is harder
to find than the ones in the other available languages.

https://adrianton3.github.io/autograms/bench.html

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

> Șapte a-uri, patru ă-uri, zece c-uri, trei d-uri, șaisprezece e-uri, treizecișiunu i-uri, cinci n-uri, cinci o-uri, șase p-uri, douăzecișitrei r-uri, patru s-uri, opt ș-uri, nouă t-uri, douăzecișitrei u-uri, șase z-uri

> Șase a-uri, cinci ă-uri, un â, un b, unsprezece c-uri, trei d-uri, nouăsprezece e-uri, un f, un g, un h, treizecișiunu i-uri, un î, un j, un k, un l, un m, douăzecișitrei n-uri, șase o-uri, șapte p-uri, un q, douăzecișitrei r-uri, cinci s-uri, opt ș-uri, nouă t-uri, un ț, patruzeci u-uri, un v, un w, un x, un y, șapte z-uri

> Fraza aceasta include zece a-uri, opt ă-uri, unsprezece c-uri, șapte d-uri, douăzecișiunu e-uri, douăzecișinouă i-uri, șase n-uri, zece o-uri, șapte p-uri, douăzecișitrei r-uri, patru s-uri, opt ș-uri, nouă t-uri, treizeci u-uri, două f-uri, două l-uri și zece z-uri.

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
