# Story events no recording covers

The details behind [to-reproduce.md](to-reproduce.md), the list of what to play. When a
recording has a message or an answer, delete its line; tick the event when none is left.

Written 2026-12-22 from the inboxes in the two recorded campaigns (every message and
every answer given), and from the story scripts (`port/src/core/story_scripts*.cpp`) and
the answer menus (`uzenetek.dat`). A recording of anything below can show whether the
port does it as the original does.

**What was recorded:** two plays, both Solarian, both with the storyline 680 ("It is time
to crush the pirates"):
- slot 12 (`slot12-state.bin`): the first part, up to the main pirate planet;
- campaign2: up to the last crystal, not to the victory.

So nothing of a Shinari or Kra'hen campaign, of the Solarian storyline 560, or of a
scenario has ever been recorded. All the free games are without stories.

**One answer is missing everywhere: no answer.** Most offers run out if left unread or
unanswered for some weeks or months. No recording lets one run out.

## How to get them

- **Another race or storyline.** The game takes the storyline not played last with that
  race, so a new Solarian game should give 560.
- **The console, in the original.** Make a file `init/config` in the game folder with the
  line `debugmode=1`, start a campaign, press Enter, type `story 101` and press Enter.
  `jump 30` moves the story timers 30 days on. The recorder does not note console
  commands, so save after typing one, load that save, and record from there. (Not tried
  yet.) Some stories refuse to start without what they need: a planet, a fleet, or an
  empire at peace with you.

## The new event code

Ported from the machine code, not yet seen in a recording, and what shows it:

| Code | Seen when |
|---|---|
| A message that runs out | any offer is left unanswered |
| A fleet through a wormhole | only after story 239, which needs the console |
| A colony whose last building goes | every building of a colony is demolished |
| A story's own spy missions | stories 127, 802, 824, 850, 852, 861 |
| Ground battles the story makes you fight on somebody else's planet | stories 808, 814, 824 |
| Two special battle set-ups for the transport in distress | story 108 |
| A shield that destroys the fleet attacking the planet | story 862 |
| The giga-bomb's attack | story 402 |
| Half-price ship designs that end | story 840 |
| A building's output cut by a shortage | story 155 |
| The earthquake's shaking, start and end | story 152, with that planet's colony screen open |
| The last rival's surrender | story 405 |

## Events that never ran

The number is the story number (the console command `story N` takes it); the numbers under it
are its messages, with the Hungarian title in brackets.

### Opening missions

Solarian and Shinari. The game picks one of each step at random; 1 or 5 comes instead of 6, and 24 instead of 22.

- [ ] **1** – Pirates have a base planet nearby. Take it, or wait too long.
  - 11 “Pirate trouble to deal with” (Megoldandó kalóz kérdés)
  - 12 “Successful raid on the pirate planet” (A kalózbolygó sikeres megszállása)
  - 13 “Failure to take quick counteraction” (Nem sikerült gyors ellencsapást mérnünk)
- [ ] **5** – An alien fleet closes in on one of your planets: win the battle, lose it, or lose the planet (story 51 follows it).
  - 51 “Unidentified ships closing in” (Ismeretlen űrhajók közelednek)
  - 53 “Space battle lost” (Az űrcsata vereséggel végződött)
  - 52 “Victory!” (Győzelem!)
  - 54 “We lost a planet, and probably the war” (Oda a bolygó, lehet, hogy a háború is)
- [ ] **51** – The second half of story 5. No message of its own.
- [ ] **24** – A trader's ship breaks down in your space: help it, or let it repair itself.
  - 241 “Help! My ship has broken down!” (Segítség! Elromlott a hajóm!)
  - 243 “I've managed to repair my ship” (Sikerült megjavítanom a hajóm)
  - 242 “Thank you!” (Köszönöm!)

### Opening missions, Shinari only

- [ ] **7** – Traders look for a supplier: a contract to deliver ships.
  - 71 “News about a forthcoming call” (Hírek az elkövetkező látogatásról)
  - 72 “New offer” (Új javaslat)
    - Choose: **Agreed** / **I'm not interested**
  - 75 “Contract obligations fulfilled” (Szerződési kötelezettségek teljesítve)
  - 73 “New offer: Spaceships wanted” (Új javaslat: űrhajó szükségeltetik)
    - Choose: **Agreed** / **I'm not interested**
  - 74 “Breach of contract” (Szerződésszegés)
- [ ] **8** – A bankrupt shipyard's ships for sale, until they run out.
  - 81 “Cheap ships available now” (Olcsó űrhajók vásárolhatók)
  - 82 “Out of stock for now” (Jelenleg nincs raktáron)
  - 83 “Come again!” (Jöjjön el újra!)
- [ ] **9** – The Traders' League offers to set up a trade pact with another empire.
  - 91 “Opportunity to make a trade pact” (Lehetőség kereskedelmi megállapodásra)
    - Choose: **Agreed** / **I need to wait a while** / **I'm not interested**
  - 92 “Last opportunity to make the pact” (Utolsó lehetőség a megállapodásra)
    - Choose: **Agreed** / **I need to wait awhile** / **I'm not interested**
- [ ] **12** – Your head of research asks for one research project to be done.
  - 121 “Suggestion for next research project” (Javaslat a következő fejlesztéshez)
  - 122 “Research is finished” (A kutatás befejeződött...)
- [ ] **19** – A reactor was sabotaged. A spy mission has to blame another empire.
  - 191 “Report on the recent incidents” (Jelentés a legújabb eseményekről)
  - 193 “Successful cover up operation” (Sikeres felderítő hadművelet)
- [ ] **20** – The astronomers found an unknown race's ship list: spy missions fetch the list and then one invention.
  - 201 “New discovery” (Új felfedezés)
  - 202 “Get the invention list” (Szerezze meg a találmányok listáját)
  - 203 “Get one of the inventions” (Szerezzen meg egy találmányt)
  - 206 “Maybe next time...” (Talán majd legközelebb...)
  - 207 “No invention to steal” (Nincs megszerzendő találmány)
  - 204 “Requested data delivered” (A szükséges adatok leszállítva)
  - 205 “Invention got” (Megvan a találmány)

### People offering their services

Solarian and Shinari.

- [ ] **177** – Maxton Claivet, a fleet commander for hire; asks for a raise later.
  - 1771 “Fleet commander offering services” (Flottaparancsnok szolgálatba állna)
    - Choose: **Agreed** / **I'm not interested**
  - 1774 “Asking for a raise” (Béremelést kér)
    - Choose: **All right** / **I won't give you a raise** / **Offer a long-term contract**
  - 1775 “My latest messages were not answered” (A múltkori üzenetemre nem jött válasz)
  - 1776 “Captain Melbis” (Melbis kapitány)
  - 1777 “Asking for next years wages” (Következő évi bérét kéri)
    - Choose: **All right** / **I do not need your services** / **Offer a long-term contract**
  - 1772 “Asking for next years wages” (Következő évi bérét kéri)
    - Choose: **All right** / **I do not need your services**
- [ ] **182** – Methanda Steel, an advisor for hire, paid yearly.
  - 1821 “Offering my services” (Felajánlom Önnek szolgálataimat)
    - Choose: **All right** / **I'm not interested**
  - 1822 “Shall we continue?” (Folytassuk?)
    - Choose: **Here is your 28.000 credits** / **I do not need your services** / **Offer a long-term contract**
  - 1823 “My request was not addressed” (Az igényeimet nem továbbították)

### People offering their services, Shinari only

- [ ] **178** – Julung Kemal's mercenary brigade attacks a target you choose.
  - 1781 “Offering our services” (Felajánljuk Önnek szolgálatunkat)
    - Choose: **All right** / **I'm not interested**
    - Choose: **About the buildings** / **I'm not interested**
    - Choose: **All right** / **I'm not interested**
  - 1782 “We have to move on” (Tovább kell mennünk)
  - 1785 “We have to move on, unfortunately” (Sajnálom, de tovább kell mennünk)
  - 1784 “There is no time to waste” (Nincs vesztegetni való időnk)
  - 1783 “Time is up, we can't wait any longer” (Lejárt az idő. Nem maradhatunk tovább)
- [ ] **184** – Maraxus Keltoran, a mercenary with a fleet, paid yearly.
  - 1841 “Offering my services” (Felajánlom Önnek szolgálataimat)
    - Choose: **Agreed** / **I can only pay 12 months in advance** / **I'm not interested**
  - 1842 “Shall we continue?” (Folytassuk?)
    - Choose: **Here is your 50.000 credits** / **I do not need your services** / **Offer a long-term contract**
  - 1843 “My request was not addressed” (Az igényeimet nem továbbították)
- [ ] **180** – Torin Torc, a training officer, wants a command.
  - 1801 “Training officer who wants to prove...” (Egy bizonyítani akar zöldfülű...)
    - Choose: **All right** / **Denied. I need you at the academy**
    - Choose: **All right** / **I'm not interested**
- [ ] **185** – A researcher who fled another empire asks for a job; the empire wants them back.
  - 1851 “Offering my services” (Felajánlom Önnek szolgálataimat)
    - Choose: **All right** / **I'm not interested**
  - 1852 “Grrrr... give him back to us!” (Grrrr... Adják vissza őt nekünk!)
    - Choose: **Never!** / **As you wish!**
- [ ] **187** – Major Lai-Cha, a military advisor who left another empire.
  - 1871 “A military advisor offering services” (Katonai tanácsos szolgálná)
    - Choose: **All right** / **I'm not interested**
  - 1872 “Shall we continue?” (Folytassuk?)
    - Choose: **Here is your 3.500 credits** / **I do not need your services** / **Offer a long-term contract**
  - 1873 “My request was not addressed” (Az igényeimet nem továbbították)

### People offering their services, Kra'hen only

- [ ] **220** – Clan Leader Talos and his small fleet.
  - 2200 “I offer my services to you, Imperator” (Felajánlom szolgálataimat Uralkodóm)
    - Choose: **Accepted** / **Come back later** / **Refused**
  - 2201 “I have returned as I promised” (Visszatértem, ahogy megígértem)
    - Choose: **Accepted** / **Come back later** / **Refused**
- [ ] **221** – War-Chief Ruuvin of the Clan of Rage.
  - 2210 “Experienced warrior seeks new Clan” (Tapasztalt harcos új klánt keres)
    - Choose: **Accepted** / **Come back later** / **Refused**
  - 2211 “I have returned as I promised” (Visszatértem, ahogy megígértem)
    - Choose: **Accepted** / **Come back later** / **Refused**
- [ ] **222** – Sa'Lon, sent by the God-Emperor.
  - 2220 “Warrior seeks new battles” (A harcos új csatába indulna)
    - Choose: **Accept** / **Refuse**
- [ ] **223** – Nol, a rogue with a small fleet, 27,000.
  - 2230 “I offer my skills to you” (Felajánlom Önnek szakértelmem)
    - Choose: **Accepted** / **Come back later** / **Refused**
  - 2231 “I offer my skills to you” (Felajánlom Önnek szakértelmem)
    - Choose: **Accepted** / **Come back later** / **Refused**
- [ ] **224** – Jagg and his rogue army, 230,000.
  - 2240 “A rougue army awaits your commands” (A martalóc sereg parancsra vár)
    - Choose: **Accepted** / **Come back later** / **Refused**
  - 2241 “A rougue army awaits your commands” (A martalóc sereg parancsra vár)
    - Choose: **Accepted** / **Come back later** / **Refused**
- [ ] **226** – T'Ral of the Clan of the Bloody Eye.
  - 2260 “The Clan of the Bloody Eye” (A Véres Szem Klán)
    - Choose: **Accept** / **Refuse**
    - Choose: **Get out!** / **Guards!**
- [ ] **227** – Ug'Ra and one destroyer, 10,000.
  - 2270 “I offer my superior ship, and my service” (Felajánlom kiváló hajóm és szolgálatom)
    - Choose: **Accepted** / **Come back later** / **Refused**
  - 2271 “I have returned as I promised” (Visszatértem, ahogy megígértem)
    - Choose: **Accepted** / **Come back later** / **Refused**

### Random events, any race

- [ ] **151** – Meteors head for a colony: shoot them down with a fleet or the planet's defences.
  - 1511 “Meteorites heading for colony” (Meteoritok tartanak a kolónia felé) [Solarian, Shinari]
  - 4511 “Meteorites heading for colony” (Meteoritok tartanak a kolónia felé) [Kra'hen]
  - 1513 “The fleet destroyed” (A flotta megsemmisült) [Solarian, Shinari]
  - 4513 “The fleet destroyed” (A flotta megsemmisült) [Kra'hen]
  - 1512 “Fleet succeeded 100%” (A flotta sikere 100%)
  - 1514 “Fleet succeeded” (A flotta sikere) [Solarian, Shinari]
  - 4514 “Fleet succeeded” (A flotta megmenekült) [Kra'hen]
  - 1519 “Critical losses” (Végzetes veszteségek) [Solarian, Shinari]
  - 4519 “Critical losses” (Végzetes veszteségek) [Kra'hen]
  - 1517 “About the damages done to the colony” (A kolónia veszteségeiről)
  - 1516 “Small losses on the endangered colony” (Kisebb veszteségek a veszélyeztetetteknél)
  - 1515 “Colony saved by defenses” (A kolóniát megvédték a védelmi erők) [Solarian, Shinari]
  - 4515 “Colony saved by defenses” (A kolóniát megvédték a védelmi erők) [Kra'hen]
- [ ] **155** – A raw material shortage halves production on one of your planets (only with 6 to 39 planets).
  - 1551 “Shortage of raw materials” (Nyersanyaghiány)
  - 1552 “Shortage of raw materials” (Nyersanyaghiány)
- [ ] **161** – Volcanic activity changes one planet's power and building costs.
  - 1611 “Volcanic activity increases” (Növekvő vulkáni aktivitás) [Solarian, Shinari]
  - 4611 “Volcanic activity increases” (Növekvő vulkáni aktivitás) [Kra'hen]
- [ ] **163** – Your current research finishes early.
  - 1631 “Breakthrough in current research” (Áttörés az aktuális kutatásban) [Solarian, Shinari]
  - 4631 “Breakthrough in current research” (Áttörés az aktuális kutatásban) [Kra'hen]
- [ ] **164** – New minerals: +20% production on one planet.
  - 1641 “Mineral quarry found” (Ásványbányát találtunk) [Solarian, Shinari]
  - 4641 “Mineral quarry found” (Ásványbányát találtunk) [Kra'hen]
- [ ] **301** – The brother of somebody you killed sends a mercenary fleet.
  - 3011 “Revenge” (Bosszú) [Solarian, Shinari]
  - 4011 “Revenge” (Bosszú) [Kra'hen]
- [ ] **302** – A trader sold faulty suits: hunt down his ship.
  - 3021 “Faulty nuclear suit causes disaster” (A selejtes nukleáris védőruha végzetes) [Solarian, Shinari]
  - 4021 “Faulty nuclear suit causes disaster” (A selejtes nukleáris védőruha végzetes) [Kra'hen]
  - 3022 “The trader bites the dust” (A kereskedő fűbe harap) [Solarian, Shinari]
  - 4022 “The trader bites the dust” (A kereskedő fűbe harap) [Kra'hen]
- [ ] **304** – Hunt down the smuggler's trade ship.
  - 3041 “We located the smuggler” (Beazonosítottuk a csempészhajót) [Solarian, Shinari]
  - 4041 “We located the smuggler” (Beazonosítottuk a csempészhajót) [Kra'hen]
  - 3042 “Smuggler eliminated” (A csempészhajó megsemmisítve) [Solarian, Shinari]
  - 4042 “Smuggler eliminated” (A csempészhajó megsemmisítve) [Kra'hen]
- [ ] **313** – Longer days on one planet.
  - 3130 “Change in the daylight hours” (A nappalok váltakozása) [Solarian, Shinari]
  - 4130 “Change in the daylight hours” (A nappalok váltakozása) [Kra'hen]
- [ ] **314** – Hackers empty the banks, until they are caught.
  - 3140 “Software pirates entered our systems” (Szoftver kalózok törtek be) [Solarian, Shinari]
  - 4140 “Software pirates entered our systems” (Szoftver kalózok törtek be) [Kra'hen]
  - 3141 “Software pirates caught” (A szoftver kalózokat elkaptuk) [Solarian, Shinari]
  - 4141 “Software pirates caught” (A szoftver kalózokat elkaptuk) [Kra'hen]

### Random events, Solarian and Shinari

- [ ] **101** – Saigo Mors, a trader, asks for an escort through a hostile zone for 10,000: deliver him, lose him, or his ship is robbed.
  - 1011 “Asking for escort” (Kíséretet igénylünk)
    - Choose: **Agreed** / **I'm not interested**
  - 1019 “I've reached your empire” (Elértem a birodalma határát)
  - 1013 “Thanks for the escort!” (Köszönjük a kíséretet!)
  - 1012 “Goal reached” (Elértük a célt)
  - 1016 “Message from the Trader's League” (Üzenet a Ker. Ligától)
- [ ] **108** – A transport under attack sends a mayday: rescue it in battle in time, or not.
  - 1081 “S.O.S. message” (S.O.S. üzenet)
  - 1082 “Thanks for your help” (Köszönöm a segítséget)
  - 1083 “Thank you for your quick action” (Köszönet a gyors intézkedésért)
- [ ] **116** – The president of the traders wants your war with an empire to end.
  - 1161 “Mutually beneficial opportunity” (Kölcsönösen előnyös lehetőség)
    - Choose: **I agree** / **I refuse**
- [ ] **139** – An independent colony is found: get it to join.
  - 1398 “Colony still hostile” (A kolónia még ellenségesen lép fel)
  - 1397 “Colony joins us” (A kolónia csatlakozik hozzánk)
  - 1391 “Independent colony found” (Független kolóniára bukkantunk)
  - 1394 “Success in negotiations” (A tárgyalások sikeresek voltak)
- [ ] **171** – Junon Tenori sells the Hypergun.
  - 1711 “Invention for sale: Hypergun” (Eladó találmány: Hiperágyú)
    - Choose: **Agreed** / **I don't have enough money** / **I'm not interested**
  - 1712 “I have returned as agreed” (Visszatértem, ahogy megegyeztünk)
    - Choose: **Yes** / **No**
  - 1713 “About the latest invention purchased” (A legutóbb megvásárolt találmányról) [Solarian]
  - 4713 “About the latest invention purchased” (A legutóbb megvásárolt találmányról) [Shinari]
- [ ] **172** – Junon Tenori sells the Black Hole generator.
  - 1721 “Invention for sale: A Black Hole creator” (Eladó találmány: Fekete lyuk gép)
    - Choose: **Agreed** / **I don't have enough money** / **I'm not interested**
  - 1722 “I have returned as agreed” (Visszatértem, ahogy megegyeztünk)
    - Choose: **Yes** / **No**
  - 1723 “About the latest invention purchased” (A legutóbb megvásárolt találmányról) [Solarian]
  - 4723 “About the latest invention purchased” (A legutóbb megvásárolt találmányról) [Shinari]
- [ ] **173** – Junon Tenori sells the Tenori hyperdrive.
  - 1731 “Invention for sale: Tenori-drive” (Eladó találmány: Tenori-hajtómű)
    - Choose: **Tell me about it** / **I'm not interested**
    - Choose: **Agreed** / **I don't have enough money** / **I'm not interested**
  - 1732 “I have returned as agreed” (Visszatértem ahogy megegyeztünk)
    - Choose: **Yes** / **No**
  - 1733 “About the latest invention purchased” (A legutóbb megvásárolt találmányról) [Solarian]
  - 4733 “About the latest invention purchased” (A legutóbb megvásárolt találmányról) [Shinari]
- [ ] **192** – Maelik sells ships and tanks at a 20% discount for a time.
  - 8130 “I will ship you anything you need” (Mindent megkap amire csak szüksége van)
    - Choose: **Agreed** / **I'm not interested**
  - 8131 “Trade agreement ended with League” (A Szövetségi ker. egyezmény megszűnt)
- [ ] **308** – Sta Kirin sells the position of something, 2,000.
  - 3081 “I can give you valuable information” (Értékes információkkal szolgálhatok)
    - Choose: **Agree** / **Refuse**
- [ ] **309** – Morgan Kam'r offers to upgrade your ships in space (story 404 then flies his ship to your fleets).
  - 3091 “Upgrading ships” (Hajókat fejlesztünk)
    - Choose: **Agreed** / **Come back later** / **I'm not interested**
- [ ] **310** – Morgan Kam'r wants his son to become a spy.
  - 3092 “Offering the service of my son and I” (A fiam és én szolgálnánk Önt)
    - Choose: **Agreed** / **I'm not interested**
  - 3093 “My lovely son” (A nagyszerű fiam)
- [ ] **404** – Morgan Kam'r's repair ship flies to your fleets and upgrades them (after 309, 310 or 311). No message.
- [ ] **312** – Typho-crystals found in a cave: pay for the project, later, or never.
  - 3120 “We have discovered intresting rocks” (Felfedeztünk néhány érdekes kőzetet)
    - Choose: **I will finance this project** / **I don't have the necessary funds. Call back later** / **It's not a good idea to attract so much attention**
  - 3121 “I returned as we previously agreed” (Visszatértem megállapodásunk szerint)
    - Choose: **I will finance this project** / **I don't have the necessary funds. Call back later** / **It's not a good idea to attract so much attention**

### Random events, Solarian only

- [ ] **128** – A trader sells the coordinates of a planet with plans on it.
  - 1287 “Returned as promised” (Ígéretünk szerint visszatértünk)
    - Choose: **All right. Send the information through** / **That is too much money** / **Come back later**
  - 1281 “Discovered an intresting planet” (Különleges bolygót fedeztünk fel)
    - Choose: **All right. Send the information through** / **That is too much money for such obscure information** / **I don't have enough money**
  - 1286 “Reporting start of search” (Jelentjük: megkezdtük a kutatást)
  - 1283 “No positive report, yet” (Még nincs érdemleges jelentenivalónk)
  - 1282 “Found some plans” (Találtunk néhány tervet)
  - 1284 “About the plans” (A tervekről)
  - 1285 “Some interesting data about the plans” (Néhány érdekes adat a tervekről)
- [ ] **166** – The football cup final: one planet celebrates.
  - 1661 “Latest news of the GFL finals” (A GFL döntő legfrissebb hírei)
- [ ] **190** – An empire's prototype ship was taken by pirates: hunt it, then give it back or keep it.
  - 1901 “Help needed” (Segítségre van szükségem)
  - 1909 “Pirate ship on radar” (Kalózhajó a radaron)
  - 1908 “Pirates escaped” (A kalózok megszöktek)
  - 1903 “Report about the latest incident” (Jelentés a legutóbbi incidensről)
  - 1902 “Pirates destroyed, awaiting orders” (A kalózok elpusztítva. Parancsra várok)
    - Choose: **Send the invention back!** / **Bring the invention to our research center!**
  - 1907 “My message was not answered” (Az üzenetemre nem jött válasz)
  - 1904 “With compliments” (Tisztelettel)
  - 1905 “With compliments” (Tisztelettel)
  - 1906 “What happened to our invention?” (Mi történt a találmányunkkal?)
    - Choose: **What invention?** / **We could not get it**

### Random events, Shinari only

- [ ] **127** – Nidawi Gatt, a refugee, wants to meet your agent (a spy mission).
  - 1271 “Important message” (Fontos üzenet)
  - 1272 “Report on rendezvous with Nidawi Gatt” (Jelentés Nidawi Gatt találkozójáról)
  - 1273 “Agent not returned” (Az ügynök nem tért vissza)
  - 1274 “Report on latest mission” (Jelentés a legutóbbi küldetésről)
- [ ] **132** – A traveller sells a planet's coordinates, 1,000.
  - 1321 “The coordinates of a planet” (A bolygó koordinátái)
    - Choose: **Agreed** / **I'm not interested**
  - 1322 “We have a report about the planet” (A bolygóval kapcsolatos jelentés)
- [ ] **133** – The same for 3,000, with another buyer interested.
  - 1331 “The coordinates of a planet - for cheap” (Bolygó koordináta olcsón)
    - Choose: **Agreed** / **I will pay you double the money!** / **I'm not interested**
  - 1333 “Ancient civilization found on the planet” (Ősi civilizációt találtunk a bolygón)
  - 1332 “We have a report about the planet” (A bolygóval kapcsolatos jelentés)
- [ ] **138** – A planet with intelligent life: recruit its people as agents.
  - 1381 “New planet discovered” (Új bolygót fedeztünk fel)
  - 1382 “Report about the aliens on the planet” (Jelentés a bolygón talált idegenekről)
    - Choose: **I agree** / **I'm not interested**
  - 1383 “One more "alien" found for agency” (Újabb idegen csatlakozna)
    - Choose: **I agree** / **I'm not interested**
  - 1384 “No one to recruit at the moment” (Jelenleg nincs sorozásra váró állomány)

### Random events, Kra'hen only

- [ ] **231** – The Seer wants to set off a supernova in an enemy system (story 2311 follows).
  - 2310 “Disturbances in the Cosmic Force” (Zavart észlelek a Kozmikus Erőben)
    - Choose: **Agree** / **Refuse**
  - 2312 “Arrived at destination” (Odaértünk a célponthoz)
- [ ] **2311** – The second half of story 231. No message.
- [ ] **232** – The Seer's vision shows planets on the map.
  - 2320 “My recent vision” (A legutóbbi látomásom)
- [ ] **233** – A slave-master: +15% production, lower morale.
  - 2330 “I offer my expertise to you, Imperator” (Uralkodóm. Felajánlom a szakértelmem)
    - Choose: **Accepted** / **Refused**
  - 2331 “I must return to my Tribe, Imperator” (Vissza kell térnem a törzsemhez Uram)
- [ ] **234** – The Ritual of Offering: sacrifice 10, 20 or 30% of the people.
  - 2340 “Ritual of Offering” (Áldozati szertartás)
    - Choose: **Offer 10% of the population** / **Offer 20% of the population** / **Offer 30% of the population**
  - 2341 “My vision of the Immaculate Seer” (Szeplőtlen Próféta szólt hozzám)
  - 2342 “My vision of the Immaculate Seer” (Szeplőtlen Próféta szólt hozzám)
- [ ] **235** – The same with 15, 25 or 35%.
  - 2350 “Ritual of Offering” (Áldozati szertartás)
    - Choose: **Offer 15% of the population** / **Offer 25% of the population** / **Offer 35% of the population**
  - 2351 “My vision of the Immaculate Seer” (Szeplőtlen Próféta szólt hozzám)
- [ ] **236** – A captured pirate captain: what to do with him.
  - 2360 “A pirate leader has been captured” (Elkaptuk a kalóz vezért)
    - Choose: **Kill him!** / **Torture him!** / **Make him a slave of our slaves!**
  - 2361 “About this pirate leader” (Ami ezt a kalóz vezért illeti)
    - Choose: **Use him to control pirate fleets and planets** / **Send him to the Emperor-God as our gift** / **Show him what real pain is!**
  - 2362 “My vision from the Immaculate Seer” (Szeplőtlen Próféta szólt hozzám)
  - 2363 “Information from the captured pirate” (A fogságba esett kalóz információja)
- [ ] **237** – The Seer shows enemy fleets for a time.
  - 2370 “Unusual movement of the Cosmic Force” (Szokatlan mozgások a Kozmikus Erőben)
  - 2371 “The movement of the Cosmic Force ceased” (A Kozmikus Erő rendellenessége megszűnt)
- [ ] **238** – The Seer raises the radar range for a time.
  - 2380 “Increase of the Cosmic Radiance” (Növekedő Kozmikus Sugárzás)
    - Choose: **Yes** / **There is no need for that!**
  - 2381 “Power of the Cosmic Radiance decreased” (A Kozmikus Sugárzás ereje csökkent)

### Solarian storyline 560 (you played 680)

- [ ] **560** – Main storyline: Prof. Zaschkin is kidnapped by organised pirates.
  - 5610 “Prof. Zaschkin was kidnapped from us” (Zaschkin professzort elrabolták tőlünk)
  - 5611 “A well organized pirate group” (Egy jól szervezett kalóz csoport)
  - 5612 “About my activities on this planet” (E bolygón végzett tevékenységeimről)
  - 5613 “Planet occupied. Details follow” (A bolygót elfoglaltuk. Részletesen.)
  - 5617 “We have safely transported the Prof” (Biztonságban visszajuttattuk a Prof.-ot)
  - 5691 “Unidentified ship on radars” (Ismeretlen jármű a radarjainkon)
- [ ] **402** – One use of the giga-bomb: the planet attacked is gone 60 days later, unless it is emptied first. No message.
- [ ] **809** – A strange unarmed ship. Attack it and the Cha'Karg declare war.
  - 8090 “You have attacked an unarmed ship” (Egy fegyvertelen hajót támadott meg)
  - 8092 “Didn't find enough data on the Cha'Kargs” (Nem találtam elég adatot a Cha'kargról)
- [ ] **810** – Another empire offers joint research, then an agent wants to spy on them.
  - 6601 “Research cooperation offered” (Kutatási együttműködést ajánlunk)
    - Choose: **Agreed** / **I'm not interested**
  - 6701 “Requesting a special mission” (Speciális küldetésre jelentkezem)
    - Choose: **All right** / **Denied!**
  - 6011 “Cooperation ends” (Az együttműködésnek vége)
  - 6711 “We have declared war” (Háborút indítunk)
  - 6602 “End of the cooperation” (Az együttműködésnek vége)
    - Choose: **I think we should continue!** / **I honor your Ruler's decision**
  - 6603 “End of the cooperation” (Az együttműködésnek vége)
  - 6702 “Mission successful” (A küldetés sikeresen végrehajtva)
    - Choose: **All right** / **No**
  - 6703 “I couldn't find proof for my theory” (Nem találtam bizonyítékot a teóriámra)
    - Choose: **All right** / **No**
  - 6709 “We have declared war” (Háborút indítunk)
- [ ] **802** – Volcano: a spy mission finds Prof. Zaschkin, a fleet fetches him, research stops the eruption, or it erupts.
  - 8020 “Volcanic activity increased recently” (Mostanában erősebb a vulkanikus aktivitás) [Solarian]
  - 9020 “Volcanic activity increased recently” (Mostanában erősebb a vulkanikus aktivitás) [Shinari]
  - 8021 “Urgent call: Volcaninc activity” (Sürgős hívás: vulkanikus aktivitás) [Solarian]
  - 9021 “Urgent call: Volcaninc activity” (Sürgős hívás: vulkanikus aktivitás) [Shinari]
  - 8022 “Chance to invite Prof. Zaschkin” (Meg lehetne hívni Zaschkin professzort) [Solarian]
  - 9022 “Chance to invite Prof. Zaschkin” (Zaschkin professzort meg lehetne hívni) [Shinari]
  - 8024 “Prof. Zaschkin rescued” (Zaschkin professzor megmenekült) [Solarian]
  - 9024 “Prof. Zaschkin rescued” (Zaschkin professzor megmenekült) [Shinari]
  - 8023 “Volcanic erruption now inevitable” (A vulkánkitörés elkerülhetetlen) [Solarian]
  - 9023 “Volcanic erruption now inevitable” (A vulkánkitörés elkerülhetetlen) [Shinari]
  - 8028 “About my recent findings” (A legutóbbi felfedezéseimről) [Solarian]
  - 9028 “About my recent findings” (A legfrissebb felfedezéseimről) [Shinari]
  - 8224 “Research completed” (A kutatás befejeződött) [Solarian]
  - 9224 “Research completed” (A kutatás befejeződött) [Shinari]
  - 8029 “Volcanic activity decreased” (A vulkanikus aktivitás csökkent) [Solarian]
  - 9029 “Volcanic activity decreased” (A vulkanikus aktivitás csökkent) [Shinari]
  - 8228 “The volcano has errupted” (Kitört a vulkán) [Solarian]
  - 9228 “The volcano has errupted” (A vulkán kitört) [Shinari]
  - 8227 “The volcano has errupted” (Kitört a vulkán) [Solarian]
  - 9227 “The volcano has errupted” (A vulkán kitört) [Shinari]
  - 8226 “The Professor agreed to cooperate” (A prof. egyetért az együttműködéssel) [Solarian]
  - 9226 “The Professor agreed to cooperate” (A prof. egyetért az együttműködéssel) [Shinari]
- [ ] **804** – Pirate fleets to destroy (objective only, no message).

### Shinari storylines 530 and 550

- [ ] **530** – Main storyline: an empire's lab accident, then the Zauls.
  - 6300 “We seek your help” (A segítségét kérjük)
    - Choose: **All right** / **I cannot risk my fleet**
  - 6301 “We need your help! Come, quickly!” (Szükségünk van a segítségére! Siessen!)
  - 8039 “You decided to save the Zauls” (Eldöntötted, hogy megvéded a zaulokat)
    - Choose: **We have regretted our action!** / **We will protect them!**
    - Choose: **All right!** / **All right, but I don't have enough money** / **We will protect them!**
  - 8037 “Important announcement” (Fontos bejelentés)
  - 8038 “Important news” (Fontos hírek)
  - 5031 “Some info on the unknown race” (Néhány adat az ismeretlen fajról)
- [ ] **550** – Main storyline: joint research, then the traders' serious problem.
  - 6601 “Research cooperation offered” (Kutatási együttműködést ajánlunk)
    - Choose: **Agreed** / **I'm not interested**
  - 5021 “Report about recent pirate activity” (Jelentés a legutolsó kalóz mozgásokról)
  - 5532 “Well done!” (Ügyes!)
    - Choose: **Agreed** / **I'm not interested**
  - 5540 “A serious problem requires your help” (Komoly problémánkban a segítségét kérjük)
    - Choose: **All right** / **I can't help you**
- [ ] **502** – Three news messages about the Solarians and their crystals.
  - 8590 “News about the Solarian Empire” (Hírek az emberi birodalomról)
  - 8594 “About the Solarian crystals” (Az emberek kristályairól)
  - 8595 “They offer a reward for the crystals” (Jutalmat ajánlanak a kristályokért)
- [ ] **801** – The Zauls' sun becomes a supernova: carry them to a new planet with transports in time.
  - 5001 “S.O.S.”
    - Choose: **I'd like to help** / **I cannot help you right now**
  - 8002 “Report on the current status” (Jelentés az aktuális helyzetről)
  - 8008 “You managed to rescue everyone” (Mindenkit sikerült kimenekítenie)
  - 8003 “Information about the newcommers” (Információk az újonnan jöttekről)
  - 8005 “Rescue mission over” (Mentőakció befejezve)
  - 8007 “The sun turned into a supernova” (A nap szupernovává alakult)
  - 8009 “Supernova exploded and we had no help” (A nova felrobbant. Senki sem segített)
  - 8010 “An urgent call from our rescue team” (Sürgős hívás a mentőcsapattól)
  - 8011 “Rescue team starved to death” (A mentőcsapat éhen halt)
- [ ] **808** – Defend another empire's planet on the ground (you fight on their planet).
  - 8083 “We waited for the help you promised” (Vártuk a segítségét, ahogy azt megígérte)
  - 8082 “Thousands died due to your carelessness” (Gondatlansága miatt ezrek haltak meg)
  - 8081 “Thank you for your help” (Köszönet a segítségért)
  - 8088 “New development possibility” (Új fejlesztési lehetőség)
- [ ] **824** – Scientists hold a lab planet hostage: three spy missions (information, radar, detonator), then a ground battle, then keep or return the planet.
  - 8241 “We seek your help again” (Újra a segítségéért folyamodunk)
    - Choose: **Help** / **Don't help**
  - 8242 “Time to improve our relationship” (Ideje megszilárdítani kapcsolatunkat)
    - Choose: **Help** / **Don't help**
  - 8243 “We are dissapointed” (Csalódottak vagyunk)
  - 8244 “Is was your last chance” (Ez volt az utolsó esélye)
  - 8253 “We hate liars such as you are” (Utáljuk az Önhöz hasonló hazugokat)
  - 8245 “Worthy info about (name)” (Értékes információ (név))
  - 8246 “Radar damaged on (name)” (A radar megsérült a (név)-n)
  - 8247 “Detonation chip removed” (A detonációs chip eltávolítva)
  - 8248 “(name) self-destructed” ((név) megsemmisítette magát)
  - 8249 “(name) self-destructed” ((név) megsemmisítette magát)
  - 8250 “Thanks for nothing...” (Köszönet a semmiért)
  - 8251 “Thanks, but...” (Köszönöm, de...)
    - Choose: **Don't return the planet** / **Return the planet**
    - Choose: **Agree to everything** / **Agree to accept the fighters**
  - 8252 “What do you think of yourself!?” (Mit képzel Ön magáról!?)
    - Choose: **Don't return the planet** / **Return the planet**
    - Choose: **Agree to everything** / **Don't agree to the research cooperation**
  - 8254 “Research cooperation termianted” (A kutatási kooperáció megszűnt)
- [ ] **850** – The Zauls' trade offer, a spy mission, and damaged ground forces.
  - 5310 “New empire offers trade agreement” (Új birodalmi kereskedelmi egyezmény)
    - Choose: **Agreed** / **I'm not interested**
  - 5311 “We offer advantegous trade agreement” (Előnyös kereskedelmi egyezményt adunk)
    - Choose: **Agreed** / **I'm not interested**
  - 8112 “Possibility to continue shipping” (Lehetőség van további szállításra)
    - Choose: **Agreed** / **I'm not interested**
  - 5320 “I have some bad feelings” (Rossz előérzeteim vannak)
    - Choose: **All right** / **Denied!**
  - 5321 “Latest report on my recent mission” (A legfrissebb jelentésem a küldetésről)
  - 5322 “Latest report on my recent mission” (A legfrissebb jelentésem a küldetésről)
  - 5328 “The problem with ground forces” (A szárazföldi alakulat problémája)
  - 5329 “Report on the latest damages” (Jelentés a veszteségekről)
- [ ] **817** – A Kul fleet attacks; survive (objective only, no message).
- [ ] **813** – The traders' cheap weapons end.
  - 8131 “Trade agreement ended with League” (A Szövetségi ker. egyezmény megszűnt)
- [ ] **814** – Rescue the trader leader's daughter from a planet by a ground battle. (In Hungarian it cannot start, see the end.)
  - 8140 “You have rescued my daughter” (Ön megmentette a lányom életét)
    - Choose: **I want your daughter to be my financial advisor** / **I'd like to have trade discounts** / **I don't want anything in return**
  - 8141 “My daughter is dead?” (Meghalt a lányom?)
  - 8142 “We have weakened the forces on the planet” (Meggyengítettük a bolygó haderejét)
- [ ] **852** – The joint research breaks down; an agent wants to look for proof.
  - 6011 “Cooperation ends” (Az együttműködésnek vége)
  - 6429 “We have to stop the research cooperation” (Le kell állítanunk a közös kutatásokat)
  - 6701 “Requesting a special mission” (Speciális küldetésre jelentkezem)
    - Choose: **All right** / **Denied!**
  - 6703 “I couldn't find proof for my theory” (Nem találtam bizonyítékot a teóriámra)
    - Choose: **All right** / **No**
  - 6709 “We have declared war” (Háborút indítunk)
  - 6708 “We caught your spy” (A kéme a kezünkben van)
- [ ] **860** – Food for the Solarians: trade away 15 to 50% of your farms' output.
  - 8600 “Recent changes in the stock exchange” (A módosítások a cserekereskedelemben)
  - 8601 “Unusual trade offer” (Szokatlan kereskedelmi ajánlat)
    - Choose: **Agreed** / **I'm not interested**
    - Choose: **Agreed** / **I'm not interested**
    - Choose: **Trade 15% of the food farms production** / **Trade 25% of the food farms production** / **Trade 35% of the food farms production** / **Trade 50% of the food farms production**
  - 8604 “End of shipping” (Szállítás befejezve)
- [ ] **861** – Spies look for a crystal; sell the news, then side with Solarians or Kra'hen.
  - 8610 “Announcement” (Bejelentés)
  - 8611 “The value of our knowledge” (A tudásunk ára)
    - Choose: **Sell the information** / **We should wait**
    - Choose: **Sell the information** / **We should wait**
  - 8612 “It is too late to sell the info” (Túl késő eladni az információt)
  - 8613 “News about the Kra'Hen race” (Hírek a Kra'Hen fajról)
    - Choose: **Help the Solarians** / **Help the Kra 'Hen**
- [ ] **862** – Lure a Kra'hen fleet away from a planet whose shield destroys any fleet that attacks.
  - 8620 “We need your help” (A segítségére van szükségünk)
  - 8621 “Thank you for your help” (Köszönjük a segítségét)
  - 8624 “We've told you. You try, you die” (Megmondtuk. Ha megpróbálja, meghal)
- [ ] **863** – Allied with the Solarians: collect 500,000, take the planets you are told to, win.
  - 8630 “We must unite our forces” (Egyesíteni kell az erőinket)
  - 8631 “Money collected. Well done!” (Összegyűlt a pénz. Remek!)
  - 8632 “You have not collected the money” (Nem gyűjtötte össze a pénzt)
  - 8633 “Your role in our attack plan” (Az Ön szerepe a haditervünkben)
  - 8634 “Your role in our attack plan” (Az Ön szerepe a haditervünkben)
  - 8635 “New objectives” (Új feladatok)
  - 8636 “Our victory is complete” (A győzelmünk teljes)
  - 8637 “We should stop the galactic alliance” (A Szövetséget meg kellene állítanunk)
- [ ] **864** – Allied with the Kra'hen against the Solarians: weaken planets, send money.
  - 8640 “I have a suggestion, my Lord” (Javaslatom lenne Uram)
  - 8649 “What did you think?!” (Mit képzelt?!)
  - 8641 “Improve relationship with the Kra'Hen” (Javítson a Kra'Hen viszonyon)
    - Choose: **Send 75% of our money!** / **Send 40% of our money!** / **We should wait**
  - 8645 “Bad news” (Rossz hírek)
  - 8646 “You helped the (name)” (Ön segítette a (név))
- [ ] **865** – Watches the Solarian–Kra'hen war: who falls first.
  - 8623 “We have won!” (Győztünk!)
  - 8622 “Humans lost the war against the Kra'hen” (Az emberek vesztette a Kra'henek ellen)
- [ ] **866** – The end of the Kra'hen alliance.
  - 8646 “You helped the (name)” (Ön segítette a (név))
  - 8622 “Humans lost the war against the Kra'hen” (Az emberek vesztette a Kra'henek ellen)
  - 8647 “We crushed the human empire” (Összezúztuk az emberek birodalmát)
- [ ] **867** – Holds back the last rival's surrender for 120 days. No message.

### Kra'hen storylines 710 and 720

- [ ] **710** – Main storyline: the lost Chief of Staff, the Kul, the crystals.
  - 8330 “The truth is revealed” (Az igazság napvilágra jutott)
  - 7250 “Prepare for the Kul invasion” (Készüljön a kul invázióra)
  - 8599 “We captured a Solarian ship” (Elfogtunk egy emberi hajót)
  - 8350 “New objectives” (Új feladat)
  - 8360 “I heard you acquired the crystal” (Hallom megszerezte a kristályt)
- [ ] **720** – Main storyline: four pirate groups, a Solarian ship, the crystals.
  - 7310 “Pirates have united their forces nearby” (A kalózok a közelben egyesítették erőiket)
  - 7320 “Destroy the pirate bases” (Semmisítsd meg a kalóz bázisokat)
  - 7330 “Eliminate the escaping fleets” (Söpörd el a menekülő flottát)
  - 8599 “We captured a Solarian ship” (Elfogtunk egy emberi hajót)
  - 7240 “About the Brotherhood of Tears” (A Könnyek Testvériségéről)
  - 8360 “I heard you acquired the crystal” (Hallom megszerezte a kristályt)
- [ ] **837** – The God-Emperor's Executor fleet joins you.
  - 8370 “My Executor fleet is on it's way” (A Végrehajtó flottám úton van)
- [ ] **842** – Colonise two planets.
  - 8420 “Orders to extend our empire” (Parancsok a birodalom növelésére)
  - 8421 “I see you take my orders seriously” (Látom komolyan veszi a parancsaimat)
  - 8429 “I am disappointed” (Csalódott vagyok)
- [ ] **815** – Exploration fleets vanish in a triangle of planets; find out why.
  - 8151 “Data about the strange triangle” (Adatok a különös háromszögről)
  - 8152 “Fleet disappeared again, but...” (A flotta újra eltűnt, de...)
  - 8153 “How is this possible” (Hogyan lehetséges ez...)
  - 5920 “Secret of the triangle” (A háromszög rejtélye)
- [ ] **830** – Train troops on the Zauls, then destroy their main planet.
  - 8309 “Supernova endangers our race” (Szupernova veszélyezteti a fajunk)
  - 8308 “New Zaul planet detected” (Új zaul bolygót fedeztek fel)
  - 8300 “New troops need training” (Az új csapatoknak gyakorlatozni kell)
  - 8301 “We have destroyed the planet” (Megsemmisítettük a bolygót)
  - 8307 “We have destroyed the planet” (Megsemmisítettük a bolygót)
  - 8306 “We have destroyed the planet” (Megsemmisítettük a bolygót)
  - 8302 “Training is over” (A gyakorlatnak vége)
  - 8303 “Our new troops failed!” (Csapataink kudarcot vallottak!)
- [ ] **831** – Research a tank turret in the time given.
  - 8310 “My new orders” (Az új parancsaim)
  - 8311 “Research has speeded up” (A kutatás felgyorsult)
  - 8312 “Research complete” (A kutatás befejeződött)
  - 8313 “Research complete” (A kutatás befejeződött)
  - 8314 “New team appointed for research” (Új csoportot bíztak meg a kutatással)
  - 8315 “I am disappointed” (Csalódott vagyok)
- [ ] **832** – Destroy the Cha'Karg empire.
  - 8320 “The time for revenge has come” (Eljött a bosszú ideje)
  - 8321 “You fail to carry out my orders?” (Kudarcot vallottál?)
- [ ] **834** – Stop the Solarians getting the crystal in the asteroids.
  - 8340 “About the Brotherhood of Tears” (A könnyek Testvériségéről)
  - 8341 “I thought my orders were clear” (A parancsaim egyértelműek, szerintem)
  - 8342 “Congratulations!” (Gratulálok!)
- [ ] **835** – Conquer an empire and find the crystal there.
  - 8352 “This was their last planet” (Ez volt az utolsó bolygójuk)
  - 8353 “The crystal was found” (A kristályt megtaláltuk)
  - 8351 “You can't deal with them?” (Nem bír velük?)
- [ ] **836** – Hold the crystal's planet.
  - 8361 “You failed to protect the planet?!” (Nem volt képes megvédeni a bolygót?!)
  - 8362 “The humans united all of the crystals” (Az emberek összerakták kristályokat)
- [ ] **841** – Research a new destroyer at half price in 280 days.
  - 8410 “New ship designs” (Új hajótervek)
  - 8412 “The completed designs” (A végleges tervek)
- [ ] **839** – Destroy a pirate fleet before it reports you.
  - 8390 “Pirate fleet reported” (Kalózflottát jeleztek)
  - 8391 “Destroyed the pirate fleet” (A kalózflotta megsemmisítve)
- [ ] **840** – Take 5 planets in the years given, then deal with the Clan of the Fist.
  - 8400 “Orders to extend our empire” (Parancs a birodalom növelésére)
  - 8402 “I heard the recent news” (Hallottam a újságot)
  - 8409 “I am disappointed” (Csalódott vagyok)
  - 8401 “The Clan Of Fist leaves” (Az Ököl Klán távozik)
  - 8403 “The Clan Of Fist leaves” (Az Ököl Klán távozik)
  - 8404 “The test” (A teszt)
  - 8405 “The fall of Clan of Fist” (Az Ököl Klán bukása)
  - 8408 “It seems the wars are over” (Úgy tűnik vége a harcoknak)
- [ ] **843** – Catch the escaping pirate fleets.
  - 8431 “The pirates fled” (A kalózok elmenekültek)
- [ ] **844** – The pirates' offer for a free passage.
  - 8441 “An offer” (Egy ajánlat)
  - 8442 “I am sending through the data” (Átküldöm az adatokat)
  - 8443 “Mission acomplished” (A küldetés sikeresen végrehajtva)
    - Choose: **Who do you think you are talking to?** / **Good work, well done!**
  - 8444 “Mission acomplished” (A küldetés sikeresen végrehajtva)
- [ ] **406** – A one-day helper that 834 and 840 start. No message.

### The last rival

Any race, once one empire is left and you are more than twice as strong.

- [ ] **405** – The last empire left asks to surrender. Accepting wins the campaign.
  - 9200 “Surrender plea message” (Megadási kérelem)
    - Choose: **Accept** / **Refuse**

## Events that ran, but not to every end

Only what no recording shows: messages that never came and answers never given.

- [ ] **4** – Terrorists and a virus (you agreed to every step and beat them)
  - 41 “Terrorists threaten to release a virus” (Terroristák vírussal fenyegetőznek), not chosen: **Let the terrorist free!**; then **I agree** / **Let the terrorist free!**
  - 44 “Failure to stop the terrorists” (A Terrorista ellenes akció megbukott)
  - 46 “Antidote found” (Megvan az ellenanyag)
- [ ] **6** – The pirate stronghold (destroyed in time)
  - 64 “Pirate stronghold destroyed” (Kalóz erődítmény megsemmisítve)
  - 63 “The opinions of the merchants” (A kereskedők véleménye)
- [ ] **10** – Colonise a planet (done in time)
  - 113 “Colonizing failed” (A küldetés sikertelenül végződött)
  - 104 “Colony building failed” (A kolóniaépítés sikertelen)
- [ ] **22** – The treasure map
  - 9221 “Treasure map found” (Kincses térképet találtunk) [Shinari]
  - 9223 “Treasure found” (Megvan a kincs) [Shinari]
- [ ] **23** – The smuggler (one of four endings seen)
  - 232 “Smuggler has accomplice” (A csempésznek bűntársa is van)
  - 236 “Accomplice caught, smuggler on the run!” (A bűntárs megvan, a csempész menekül!)
  - 233 “Smuggler caught” (Elkaptuk a csempészt)
  - 235 “Smuggler escaped” (A csempész megszökött)
- [ ] **102** – The war trader's escort (it started but ended at once, so nothing of it was seen)
  - 1021 “Escort needed urgently” (Kíséret kellene, mégpedig sürgősen)
    - Choose: **Agreed** / **I'm not interested**
  - 1029 “I've reached your empire” (Elértem a birodalma határát)
  - 1022 “My mission is accomplished” (Az én küldetésem a végéhez ért)
  - 1026 “Message from the Trader's League” (Üzenet a Ker. Ligától)
- [ ] **117** – The traders' trade agreement (accepted)
  - 1171 “Help in creating a trade agreement” (Segítség a kereskedelmi szerződésnél), not chosen: **I refuse**
- [ ] **118** – Missing trader ships
  - 1191 “Investigate recent trader ship losses” (Mérje fel a kereskedőhajók veszteségeit)
  - 1181 “Trader ship eliminated” (A kereskedő hajó megsemmisítve)
- [ ] **124** – The captain who set a trap
  - 1243 “Congratulations, captain” (Fogadja elismerésemet kapitány!)
- [ ] **129** – The artifact seller (it started but ended at once)
  - 1291 “Want to trade planet's coordinates” (Kíván kereskedni bolygók adataival?)
    - Choose: **Agreed** / **I'm not interested**
  - 1296 “Reporting the start of the search” (Jelentjük: megkezdtük a kutatást)
  - 1293 “No positive report, sorry” (Sajnáljuk, semmi érdemleges)
  - 1292 “Found some plans” (Találtunk néhány tervet)
  - 1295 “Some intresting data about the plans” (Néhány érdekes adat a tervekről)
- [ ] **137** – An unexplored planet with plans (it started but ended at once)
  - 1371 “Strange signals received” (Különös jelzéseket fogtunk) [Solarian]
  - 4371 “Strange signals received” (Különös jeleket fogtunk) [Kra'hen]
  - 5371 “Strange signals received” (Különös jelzéseket fogtunk) [Shinari]
  - 1375 “Planet already inhabited.” (A bolygót már benépesítették)
  - 1372 “Found some plans” (Találtunk néhány tervet)
- [ ] **142** – The hyper-tunnel
  - 1421 “New breakthrough discovery” (Újabb világmegváltó felfedezés) [Solarian, Shinari]
  - 4421 “New breakthrough discovery” (Új világmegváltó felfedezés) [Kra'hen]
  - 1425 “Hyper-tunnel fleet returned safely” (A hiperűr-flotta sikeresen visszatért)
  - 1423 “Fleet assumed lost” (A flotta feltehetőleg megsemmisült) [Solarian, Shinari]
  - 4423 “Fleet assumed lost” (A flotta feltehetően eltűnt) [Kra'hen]
- [ ] **170** – An invention for sale (it started but ended at once)
  - 1701 “Invention for sale” (Eladó találmány) [Solarian, Shinari]
    - Choose: **Agreed** / **I don't have enough money**
  - 1702 “I have returned as we agreed” (Visszatértem, ahogy megegyeztünk) [Solarian, Shinari]
    - Choose: **Yes** / **No**
  - 4701 “Invention for sale” (Eladó találmányok) [Kra'hen]
    - Choose: **Agreed** / **I don't have enough money**
  - 4702 “I have returned as we agreed” (Visszatértem ahogy megegyeztünk) [Kra'hen]
    - Choose: **Yes** / **No**
- [ ] **176** – Ranik Fulsom
  - 1761 “Offering my services to you” (Felajánlom Önnek szolgálataimat), not chosen: **I'm not interested**
  - 1762 “Requesting payment” (Fizetésre vár), not chosen: **I do not need your services** / **Offer a long-term contract**
  - 1763 “Breach of our agreement” (Megszegte a megállapodásunkat)
- [ ] **179** – Eris Lucan
  - 1791 “Offering my service and my fleet” (Felajánlom szolgálataimat és flottámat), not chosen: **We don't need you** / **I'm not interested**
- [ ] **181** – Admiral Gairon
  - 1811 “Offering my services” (Felajánlom Önnek szolgálataimat), not chosen: **All right** / **I'm not interested**; then **I'm not interested**
  - 1813 “My message was not answered” (A üzenetemre nem jött válasz)
- [ ] **305** – Information for sale (bought)
  - 3051 “Do you want some information?” (Szüksége van információkra?), not chosen: **Come back later** / **I am not intrested**
  - 3052 “My assignment is over” (A megbízatásom véget ért)
- [ ] **311** – Morgan Kam'r in trouble (not rescued)
  - 3095 “Thanks for your help” (Köszönöm a segítségét)
    - Choose: **Agreed** / **I'm not interested**
- [ ] **315** – The researchers' strike (it started but the message never came)
  - 3150 “Researchers on strike” (A kutatók sztrájkolnak)
  - 3151 “Development resumed as normal today” (A fejlesztés a szokott módon folyik)
- [ ] **316** – Ion storm
  - 4160 “Ion storm damaged our radars” (Ion vihar rongálta meg a radarunkat) [Kra'hen]
- [ ] **501** – The Brotherhood of Tears
  - 8551 “News about the Brotherhood of Tears” (Hírek a Könnyek Testvériségéről)
  - 8553 “News about the Brotherhood of Tears” (Hírek a Könnyek Testvériségéről)
  - 8556 “Research results of the "TEARS"” (Kutatási eredmények a "Könnyek"-ről)
- [ ] **806** – The mafia (the police caught them)
  - 8063 “New target for the mafia” (Új célpont a maffiának)
  - 8068 “Planet lost” (A bolygó elveszett)
  - 8062 “The mafia has taken compete control” (A maffia teljesen átvette a hatalmat)
- [ ] **807** – Silveda, the lady pirate (you agreed to marry, then broke the rules)
  - 6840 “Beneficial offer to end the war” (Pénzajánlat a béke reményében), not chosen: **You want peace?**; then **I'll marry her... For 50,000 credits** / **I'm not interested**
  - 6841 “Reply to that barbaric agreement” (Válasz a barbár egyezségre), not chosen: **I don't want to fight**
  - 8071 “I just hate it when I'm right” (Utálom amikor igazam van)
  - 8079 “You lost, and now I am free” (Vesztett, én pedig most szabad vagyok)
  - 8074 “You won. Take your prize” (Győzött. Vegye el a jussát)
    - Choose: **You should be my wife** / **Promise me, that you will leave my empire** / **You should become my fleet leader**
  - 8075 “I'm here to join you” (Azért vagyok itt, hogy csatlakozzam)
- [ ] **816** – Prof. Zaschkin's pirate base
  - 5614 “Planet evacuation started” (A bolygó evakuálása megkezdődött)
  - 5615 “We have found Prof. Zaschkin” (Zaschkin professzor nálunk van)
- [ ] **854** – The drug dealing on a planet
  - 8543 “The drug dealing has stopped” (A drogárusítás megszűnt)
  - 8541 “New riot” (Új lázadás)
  - 8545 “The police caught the drug mafia” (A rendőrség elkapta a drog-maffiát)
- [ ] **856** – The first crystal, in the asteroids (20 fighters sent)
  - 8562 “I have found a crystal” (Találtam egy kristályt), not chosen: **You'll get 30,000** / **Give me the information for free!**
  - 8569 “Alien fleet nearing the asteroid” (Idegen flotta az aszteroida közelében)
  - 8563 “We have arrived” (Megérkeztünk), not chosen: **Send in all ships!** / **We will wait**; then **Send in 5 fighters!** / **Send in all the fighters!**
  - 8564 “We have arrived” (Megérkeztünk)
    - Choose: **All right** / **You must attempt to get the crystal!**
  - 8567 “We have arrived” (Megérkeztünk)
    - Choose: **Yes** / **No, we should wait**
  - 8559 “Failed to catch the crystal” (Nem sikerült elcsípni a kristályt)
  - 8565 “Report of the casulties” (Jelentés az áldozatokról)
  - 8568 “Report of the casulties” (Jelentés az áldozatokról)
- [ ] **857** – The second crystal, held by an empire (ended by paying 2,000,000 in the diplomacy screen)
  - 8570 “Two possibilities at the moment” (Jelen pillanatban két lehetőség van)
  - 8579 “Unfortunate outcome” (Szerencsétlen végkifejlet)
  - 8574 “Our diplomats have got the crystal” (A diplomaták megszerezték a kristályt)
  - 8572 “The enemy was obliterated” (Az ellenség kiirtva)
  - 8571 “Third crystal found” (Megtalálták a harmadik kristályt)
- [ ] **858** – The last crystal
  - 8589 “Our victory is complete” (A győzelmünk teljes)

## Scenarios

No scenario was ever recorded. Four have scripts: Protect the Toluen (370, 361), Light
Heart (362), Swarm! (369, 371) and Neighbors (374, 361). They have no messages or
choices; they make fleets and decide when you win.

## Events the game never starts

Their scripts exist, but nothing starts them in a normal game: 11, 21, 131, 136, 144–149,
153, 156, 165, 169, 174, 183, 186, 188, 189, 191, 228–230, 239, 303, 307, 360, 363–368,
372, 373, 375, 805, 811, 818, 868, 902–918 and 2301. Most can still be started with the console.
The network stories 1001–1006 are not ported.

## Choices that do nothing in the original

- **Story 172**, second offer (1722): the script waits for answers 5 and 6, but the menu
  has 2 "Yes" and 3 "No" (and 4 in Hungarian). "No" works; "Yes" buys nothing.
- **Story 550**, the trader's kidnapped daughter (5540), **in Hungarian**: the script waits
  for answer 4, but the Hungarian menu's "Rendben" is 2. So story 814 (the rescue) can
  only start with the English files.
