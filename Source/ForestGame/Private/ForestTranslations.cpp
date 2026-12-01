#include "ForestLanguage.h"

/**
 * Spanish and Italian for every English text of the game, found by the English
 * text itself.  To translate a new text, add a line with its English exactly as
 * written in the code (the same %s and %d, in the same order).
 */
namespace
{
	struct FTranslation
	{
		const TCHAR* English;
		const TCHAR* Spanish;
		const TCHAR* Italian;
	};

	const FTranslation GTable[] = {
		// --- Title screen and the wake-up -------------------------------------
		{TEXT("A sleeping forest is waiting for you to wake up."), TEXT("Un bosque dormido espera a que despiertes."), TEXT("Una foresta addormentata aspetta il tuo risveglio.")},
		{TEXT("Gather  ·  Befriend  ·  Build  ·  Survive the night"), TEXT("Recolecta  ·  Haz amigos  ·  Construye  ·  Sobrevive a la noche"), TEXT("Raccogli  ·  Fai amicizia  ·  Costruisci  ·  Sopravvivi alla notte")},
		{TEXT("PLAY"), TEXT("JUGAR"), TEXT("GIOCA")},
		{TEXT("The sun goes down. You lie down in the grass..."), TEXT("El sol se pone. Te tumbas en la hierba..."), TEXT("Il sole tramonta. Ti sdrai nell'erba...")},
		{TEXT("The night passes over the forest."), TEXT("La noche pasa sobre el bosque."), TEXT("La notte passa sulla foresta.")},
		{TEXT("The rain has stopped."), TEXT("La lluvia ha parado."), TEXT("La pioggia si è fermata.")},
		{TEXT("Somewhere above you, the leaves are still dripping..."), TEXT("En algún lugar sobre ti, las hojas todavía gotean..."), TEXT("Da qualche parte sopra di te, le foglie gocciolano ancora...")},
		{TEXT("The forest breathes slowly. So do you."), TEXT("El bosque respira despacio. Tú también."), TEXT("La foresta respira piano. Anche tu.")},
		{TEXT("Light slips between the branches..."), TEXT("La luz se cuela entre las ramas..."), TEXT("La luce scivola tra i rami...")},
		{TEXT("You open your eyes."), TEXT("Abres los ojos."), TEXT("Apri gli occhi.")},
		{TEXT("Slowly, you rise. The forest has been waiting for you."), TEXT("Despacio, te levantas. El bosque te esperaba."), TEXT("Piano piano, ti alzi. La foresta ti aspettava.")},
		{TEXT("[Space]  Skip"), TEXT("[Espacio]  Saltar"), TEXT("[Spazio]  Salta")},
		{TEXT("The rain has stopped. Morning rises between the pines..."), TEXT("La lluvia ha parado. La mañana se alza entre los pinos..."), TEXT("La pioggia si è fermata. Il mattino sorge tra i pini...")},
		{TEXT("You open your eyes, lying in the heart of the forest."), TEXT("Abres los ojos, tumbada en el corazón del bosque."), TEXT("Apri gli occhi, distesa nel cuore della foresta.")},
		{TEXT("You get up. The animals of the forest need you."), TEXT("Te levantas. Los animales del bosque te necesitan."), TEXT("Ti alzi. Gli animali della foresta hanno bisogno di te.")},
		{TEXT("The forest holds its breath..."), TEXT("El bosque contiene la respiración..."), TEXT("La foresta trattiene il respiro...")},
		{TEXT("Morning is here. Gather food and wood, win the animals' trust, build your camp (B)."), TEXT("Ya es de día. Recoge comida y madera, gánate la confianza de los animales, construye tu campamento (B)."), TEXT("È mattina. Raccogli cibo e legna, conquista la fiducia degli animali, costruisci il tuo accampamento (B).")},

		// --- Animals --------------------------------------------------------------
		{TEXT("eating"), TEXT("come"), TEXT("mangia")},
		{TEXT("hiding from the rain"), TEXT("se protege de la lluvia"), TEXT("si ripara dalla pioggia")},
		{TEXT("scared!"), TEXT("¡tiene miedo!"), TEXT("ha paura!")},
		{TEXT("looking for food"), TEXT("busca comida"), TEXT("cerca cibo")},
		{TEXT("curious"), TEXT("curioso"), TEXT("curioso")},
		{TEXT("stays at camp"), TEXT("se queda en el campamento"), TEXT("resta all'accampamento")},
		{TEXT("hungry: coming for you!"), TEXT("hambriento: ¡viene a por ti!"), TEXT("affamato: ti viene addosso!")},
		{TEXT("hungry: growls"), TEXT("hambriento: gruñe"), TEXT("affamato: ringhia")},
		{TEXT("hungry"), TEXT("tiene hambre"), TEXT("ha fame")},
		{TEXT("to "), TEXT("a "), TEXT("a ")},
		{TEXT("the shadow wolf"), TEXT("el lobo de las sombras"), TEXT("il lupo delle ombre")},
		{TEXT("the black boar"), TEXT("el jabalí negro"), TEXT("il cinghiale nero")},

		// --- Items and the build menu ------------------------------------------
		{TEXT("mushrooms"), TEXT("setas"), TEXT("funghi")},
		{TEXT("mushroom"), TEXT("seta"), TEXT("fungo")},
		{TEXT("berries"), TEXT("bayas"), TEXT("bacche")},
		{TEXT("berry"), TEXT("baya"), TEXT("bacca")},
		{TEXT("wood"), TEXT("madera"), TEXT("legna")},
		{TEXT("stones"), TEXT("piedras"), TEXT("pietre")},
		{TEXT("stone"), TEXT("piedra"), TEXT("pietra")},
		{TEXT("Campfire"), TEXT("Hoguera"), TEXT("Falò")},
		{TEXT("Light and warmth. Tame animals sleep by it at night."), TEXT("Luz y calor. Los animales domesticados duermen junto a ella."), TEXT("Luce e calore. Gli animali addomesticati ci dormono accanto.")},
		{TEXT("Feeder"), TEXT("Comedero"), TEXT("Mangiatoia")},
		{TEXT("Holds 6 berries. Hungry animals come to eat and learn to trust you."), TEXT("Guarda 6 bayas. Los animales hambrientos vienen a comer y aprenden a confiar en ti."), TEXT("Contiene 6 bacche. Gli animali affamati vengono a mangiare e imparano a fidarsi di te.")},
		{TEXT("Shelter"), TEXT("Refugio"), TEXT("Riparo")},
		{TEXT("A log roof. Animals hide under it from the rain."), TEXT("Un techo de troncos. Los animales se protegen de la lluvia."), TEXT("Un tetto di tronchi. Gli animali ci si riparano dalla pioggia.")},
		{TEXT("Fence"), TEXT("Valla"), TEXT("Recinto")},
		{TEXT("A piece of fence for your camp."), TEXT("Un trozo de valla para tu campamento."), TEXT("Un pezzo di recinto per il tuo accampamento.")},
		{TEXT("Lantern"), TEXT("Farol"), TEXT("Lanterna")},
		{TEXT("Lights up by itself at night."), TEXT("Se enciende sola por la noche."), TEXT("Si accende da sola di notte.")},
		{TEXT("Log bench"), TEXT("Banco de tronco"), TEXT("Panca di tronco")},
		{TEXT("A place to sit and watch the sky."), TEXT("Un sitio para sentarse a mirar el cielo."), TEXT("Un posto per sedersi a guardare il cielo.")},

		// --- The game manager ---------------------------------------------------
		{TEXT("Gather wood, stones and berries. Feed the animals until they trust you, and build your camp (B)."), TEXT("Recoge madera, piedras y bayas. Alimenta a los animales hasta que confíen en ti y construye tu campamento (B)."), TEXT("Raccogli legna, pietre e bacche. Nutri gli animali finché si fidano di te e costruisci il tuo accampamento (B).")},
		{TEXT("%s stays here at the camp."), TEXT("%s se queda aquí, en el campamento."), TEXT("%s resta qui, all'accampamento.")},
		{TEXT("%s follows you again."), TEXT("%s vuelve a seguirte."), TEXT("%s ti segue di nuovo.")},
		{TEXT("[E] Build here   [R] Turn   [Right click] Cancel"), TEXT("[E] Construir aquí   [R] Girar   [Clic derecho] Cancelar"), TEXT("[E] Costruisci qui   [R] Ruota   [Clic destro] Annulla")},
		{TEXT("Not here: find a flat, open spot   [Right click] Cancel"), TEXT("Aquí no: busca un sitio llano y despejado   [Clic derecho] Cancelar"), TEXT("Non qui: trova un posto piano e libero   [Clic destro] Annulla")},
		{TEXT("[E]  Pick up %s"), TEXT("[E]  Recoger: %s"), TEXT("[E]  Raccogli: %s")},
		{TEXT("[E]  Give %s %s   [F] Stay / follow"), TEXT("[E]  Dar %s %s   [F] Quieto / sígueme"), TEXT("[E]  Dai %s %s   [F] Resta / seguimi")},
		{TEXT("[E]  Pet %s   [F] Stay / follow"), TEXT("[E]  Acariciar: %s   [F] Quieto / sígueme"), TEXT("[E]  Accarezza %s   [F] Resta / seguimi")},
		{TEXT("%s would like %s"), TEXT("%s quiere: %s"), TEXT("%s vorrebbe: %s")},
		{TEXT("[E]  Give %s %s%s"), TEXT("[E]  Dar %s %s%s"), TEXT("[E]  Dai %s %s%s")},
		{TEXT("  (its favourite!)"), TEXT("  (¡su favorito!)"), TEXT("  (il suo preferito!)")},
		{TEXT("[E]  Fill the feeder with berries (%d / %d)"), TEXT("[E]  Llenar el comedero de bayas (%d / %d)"), TEXT("[E]  Riempi la mangiatoia di bacche (%d / %d)")},
		{TEXT("The feeder needs berries (%d / %d)"), TEXT("El comedero necesita bayas (%d / %d)"), TEXT("La mangiatoia ha bisogno di bacche (%d / %d)")},
		{TEXT("+%s  (%d in your basket)"), TEXT("+%s  (%d en tu cesta)"), TEXT("+%s  (%d nel tuo cesto)")},
		{TEXT("%s loves that."), TEXT("¡%s está encantado!"), TEXT("%s è felicissimo!")},
		{TEXT("%s trusts you now and follows you! (%d / %d tame)"), TEXT("¡%s ya confía en ti y te sigue! (%d / %d domesticados)"), TEXT("%s ora si fida di te e ti segue! (%d / %d addomesticati)")},
		{TEXT("Yum, its favourite! %s trusts you more (%d%%)."), TEXT("¡Ñam, su favorito! %s confía más en ti (%d%%)."), TEXT("Gnam, il suo preferito! %s si fida di più (%d%%).")},
		{TEXT("Yum! %s trusts you a little more (%d%%)."), TEXT("¡Ñam! %s confía un poco más en ti (%d%%)."), TEXT("Gnam! %s si fida un po' di più (%d%%).")},
		{TEXT("%s eats happily."), TEXT("%s come con gusto."), TEXT("%s mangia contento.")},
		{TEXT("You have nothing %s eats... It loves %s."), TEXT("No tienes nada que dar %s... Le encantan: %s."), TEXT("Non hai niente da dare %s... Adora: %s.")},
		{TEXT("You put %s in the feeder."), TEXT("Pones %s en el comedero."), TEXT("Metti %s nella mangiatoia.")},
		{TEXT("Every animal of the forest trusts you! The forest thanks you."), TEXT("¡Todos los animales del bosque confían en ti! El bosque te da las gracias."), TEXT("Tutti gli animali della foresta si fidano di te! La foresta ti ringrazia.")},
		{TEXT("%s needs %s."), TEXT("%s: hace falta %s."), TEXT("%s: servono %s.")},
		{TEXT("Not here: find a flat, open spot."), TEXT("Aquí no: busca un sitio llano y despejado."), TEXT("Non qui: trova un posto piano e libero.")},
		{TEXT("%s built!"), TEXT("¡%s construido!"), TEXT("%s costruito!")},
		{TEXT("A fresh camp: basket, buildings and the animals' trust are cleared."), TEXT("Campamento nuevo: cesta, construcciones y confianza de los animales borradas."), TEXT("Nuovo accampamento: cesto, costruzioni e fiducia degli animali cancellati.")},

		// --- The HUD ----------------------------------------------------------------
		{TEXT("Animals tamed: %d / %d"), TEXT("Animales domesticados: %d / %d"), TEXT("Animali addomesticati: %d / %d")},
		{TEXT("BUILD  —  press a number   [B] Close"), TEXT("CONSTRUIR  —  pulsa un número   [B] Cerrar"), TEXT("COSTRUISCI  —  premi un numero   [B] Chiudi")},
		{TEXT("[E] Pick up / feed / pet"), TEXT("[E] Recoger / alimentar / acariciar"), TEXT("[E] Raccogli / nutri / accarezza")},
		{TEXT("[F] Tame animal: stay / follow"), TEXT("[F] Animal domesticado: quieto / sígueme"), TEXT("[F] Animale addomesticato: resta / seguimi")},
		{TEXT("[B] Build"), TEXT("[B] Construir"), TEXT("[B] Costruisci")},
		{TEXT("[H] Hide this help   [F9] New camp"), TEXT("[H] Ocultar ayuda   [F9] Campamento nuevo"), TEXT("[H] Nascondi l'aiuto   [F9] Nuovo accampamento")},
		{TEXT("Day %d  -  %02d:%02d  -  %s"), TEXT("Día %d  -  %02d:%02d  -  %s"), TEXT("Giorno %d  -  %02d:%02d  -  %s")},

		// --- Night, survival, seasons -----------------------------------------
		{TEXT("Night falls... Something is moving in the dark. Stay close to a campfire!"), TEXT("Cae la noche... Algo se mueve en la oscuridad. ¡Quédate cerca de una hoguera!"), TEXT("Scende la notte... Qualcosa si muove nel buio. Resta vicino a un falò!")},
		{TEXT("Dawn! The creatures of the night flee into the trees."), TEXT("¡El alba! Las criaturas de la noche huyen entre los árboles."), TEXT("L'alba! Le creature della notte fuggono tra gli alberi.")},
		{TEXT("Red eyes in the dark... %s is hunting you. Run to a fire!"), TEXT("Ojos rojos en la oscuridad... %s te está cazando. ¡Corre hacia un fuego!"), TEXT("Occhi rossi nel buio... %s ti sta cacciando. Corri verso un fuoco!")},
		{TEXT("You fainted...\nThe forest is dangerous when its animals are hungry."), TEXT("Te has desmayado...\nEl bosque es peligroso cuando sus animales tienen hambre."), TEXT("Sei svenuta...\nLa foresta è pericolosa quando i suoi animali hanno fame.")},
		{TEXT("%s is hungry and growls... Feed it or step back!"), TEXT("%s tiene hambre y gruñe... ¡Dale de comer o retrocede!"), TEXT("%s ha fame e ringhia... Dagli da mangiare o allontanati!")},
		{TEXT("Ouch! %s bit you. Give it some food!"), TEXT("¡Ay! %s te ha mordido. ¡Dale algo de comer!"), TEXT("Ahi! %s ti ha morso. Dagli qualcosa da mangiare!")},
		{TEXT("You wake up by your campfire, rested."), TEXT("Te despiertas junto a tu hoguera, descansada."), TEXT("Ti svegli accanto al tuo falò, riposata.")},
		{TEXT("You wake up where your journey began. Build a campfire to wake up there."), TEXT("Te despiertas donde empezó tu viaje. Construye una hoguera para despertar allí."), TEXT("Ti svegli dove è iniziato il tuo viaggio. Costruisci un falò per svegliarti lì.")},
		{TEXT("Spring"), TEXT("Primavera"), TEXT("Primavera")},
		{TEXT("Summer"), TEXT("Verano"), TEXT("Estate")},
		{TEXT("Autumn"), TEXT("Otoño"), TEXT("Autunno")},
		{TEXT("Winter"), TEXT("Invierno"), TEXT("Inverno")},
		{TEXT("Spring is here: the forest turns green again."), TEXT("Llega la primavera: el bosque vuelve a ser verde."), TEXT("È primavera: la foresta torna verde.")},
		{TEXT("Summer: long warm days."), TEXT("Verano: días largos y cálidos."), TEXT("Estate: lunghe giornate calde.")},
		{TEXT("Autumn: the leaves turn gold and red, the animals fill up before winter."), TEXT("Otoño: las hojas se vuelven doradas y rojas, los animales comen antes del invierno."), TEXT("Autunno: le foglie diventano d'oro e rosse, gli animali si riempiono prima dell'inverno.")},
		{TEXT("Winter: snow is coming and food is scarce. Hungry animals are dangerous!"), TEXT("Invierno: llega la nieve y escasea la comida. ¡Los animales hambrientos son peligrosos!"), TEXT("Inverno: arriva la neve e il cibo scarseggia. Gli animali affamati sono pericolosi!")},
		// --- Fire, cooking, the dark, tracks, the journal (Nov 27) ---------
		{TEXT("The fire is full of wood (%s left)"), TEXT("La hoguera está llena de leña (quedan %s)"), TEXT("Il fuoco è pieno di legna (restano %s)")},
		{TEXT("The lantern is full (%s of light)"), TEXT("El farol está lleno (%s de luz)"), TEXT("La lanterna è piena (%s di luce)")},
		{TEXT("The fire needs wood (%s left)"), TEXT("La hoguera necesita leña (quedan %s)"), TEXT("Il fuoco ha bisogno di legna (restano %s)")},
		{TEXT("The fire is out. Bring wood to light it again."), TEXT("La hoguera se ha apagado. Trae leña para volver a encenderla."), TEXT("Il fuoco è spento. Porta della legna per riaccenderlo.")},
		{TEXT("The lantern needs resin (%s left)"), TEXT("El farol necesita resina (quedan %s)"), TEXT("La lanterna ha bisogno di resina (restano %s)")},
		{TEXT("The lantern is empty. Resin lights it (wood piles, the axe on trees)."), TEXT("El farol está vacío. La resina lo enciende (montones de leña, el hacha en los árboles)."), TEXT("La lanterna è vuota. La resina la accende (cataste di legna, l'ascia sugli alberi).")},
		{TEXT("[E]  Light the fire with a log"), TEXT("[E]  Encender la hoguera con un tronco"), TEXT("[E]  Accendi il fuoco con un ciocco")},
		{TEXT("[E]  Fill the lantern with resin"), TEXT("[E]  Llenar el farol de resina"), TEXT("[E]  Riempi la lanterna di resina")},
		{TEXT("[E]  Add a log to the fire (%s left)"), TEXT("[E]  Echar un tronco a la hoguera (quedan %s)"), TEXT("[E]  Aggiungi un ciocco al fuoco (restano %s)")},
		{TEXT("[E]  Add resin to the lantern (%s left)"), TEXT("[E]  Añadir resina al farol (quedan %s)"), TEXT("[E]  Aggiungi resina alla lanterna (restano %s)")},
		{TEXT("The fire crackles: %d:%02d of fire."), TEXT("La hoguera chisporrotea: %d:%02d de fuego."), TEXT("Il fuoco scoppietta: %d:%02d di fuoco.")},
		{TEXT("The lantern is filled: %d:%02d of light."), TEXT("El farol está lleno: %d:%02d de luz."), TEXT("La lanterna è piena: %d:%02d di luce.")},
		{TEXT("[K] Cook at the fire   [V] Read tracks   [J] Journal"), TEXT("[K] Cocinar en el fuego   [V] Leer huellas   [J] Diario"), TEXT("[K] Cucina sul fuoco   [V] Leggi le tracce   [J] Diario")},
		{TEXT("Hot forest soup! +1 heart. You feel warm: the dark won't chill you, hunger comes slowly."), TEXT("¡Sopa del bosque bien caliente! +1 corazón. Tienes calor: la oscuridad no te helará y el hambre llega despacio."), TEXT("Zuppa del bosco bollente! +1 cuore. Senti caldo: il buio non ti gela e la fame arriva piano.")},
		{TEXT("You eat a %s. Delicious!"), TEXT("Comes: %s. ¡Delicioso!"), TEXT("Mangi: %s. Delizioso!")},
		{TEXT("Ugh, that raw mushroom tasted wrong... A tummy ache! Cook them on the fire (K)."), TEXT("Puaj, esa seta cruda sabía mal... ¡Dolor de barriga! Cocínalas en el fuego (K)."), TEXT("Bleah, quel fungo crudo aveva un brutto sapore... Mal di pancia! Cuocili sul fuoco (K).")},
		{TEXT("You eat a raw %s. Cooked on the fire (K), it would feed you much more."), TEXT("Comes crudo: %s. Cocinado en el fuego (K), te alimentaría mucho más."), TEXT("Mangi crudo: %s. Cotto sul fuoco (K), ti sfamerebbe molto di più.")},
		{TEXT("Roast berry skewer"), TEXT("Brocheta de bayas"), TEXT("Spiedino di bacche")},
		{TEXT("+35 food"), TEXT("+35 comida"), TEXT("+35 cibo")},
		{TEXT("Grilled mushroom"), TEXT("Seta a la brasa"), TEXT("Fungo alla griglia")},
		{TEXT("+40 food, +½ heart"), TEXT("+40 comida, +½ corazón"), TEXT("+40 cibo, +½ cuore")},
		{TEXT("Forest soup"), TEXT("Sopa del bosque"), TEXT("Zuppa del bosco")},
		{TEXT("+70 food, +1 heart, keeps you warm"), TEXT("+70 comida, +1 corazón, te da calor"), TEXT("+70 cibo, +1 cuore, ti tiene al caldo")},
		{TEXT("COOK on the fire  —  press a number   [K] Close"), TEXT("COCINAR en el fuego  —  pulsa un número   [K] Cerrar"), TEXT("CUCINA sul fuoco  —  premi un numero   [K] Chiudi")},
		{TEXT("In the light: safe from the dark"), TEXT("En la luz: a salvo de la oscuridad"), TEXT("Nella luce: al riparo dal buio")},
		{TEXT("In the dark: %d %%  —  find light!"), TEXT("En la oscuridad: %d %%  —  ¡busca luz!"), TEXT("Nel buio: %d %%  —  trova la luce!")},
		{TEXT("Warm from the soup: %s"), TEXT("Caliente por la sopa: %s"), TEXT("Al caldo grazie alla zuppa: %s")},
		{TEXT("Shivering, you blow the embers back to life. Find wood quickly!"), TEXT("Temblando, reavivas las brasas. ¡Busca leña rápido!"), TEXT("Tremando, ravvivi le braci. Trova presto della legna!")},
		{TEXT("The fire is out. Put a log on it first (E)."), TEXT("La hoguera está apagada. Primero echa un tronco (E)."), TEXT("Il fuoco è spento. Prima mettici un ciocco (E).")},
		{TEXT("Cooking needs a campfire: stand by one (build it with B)."), TEXT("Para cocinar hace falta una hoguera: ponte a su lado (constrúyela con B)."), TEXT("Per cucinare serve un falò: mettiti accanto (costruiscilo con B).")},
		{TEXT("The fire is full: wait for a meal to be done."), TEXT("El fuego está lleno: espera a que un plato esté listo."), TEXT("Il fuoco è pieno: aspetta che un piatto sia pronto.")},
		{TEXT("You need %s."), TEXT("Necesitas %s."), TEXT("Ti serve %s.")},
		{TEXT("%s goes on the fire (%ds)."), TEXT("%s al fuego (%ds)."), TEXT("%s sul fuoco (%ds).")},
		{TEXT("It smells good: %s is ready! (in your basket, C eats)"), TEXT("Huele bien: ¡%s está listo! (en tu cesta, C para comer)"), TEXT("Che profumo: %s è pronto! (nel tuo cesto, C per mangiare)")},
		{TEXT("%s (the fire is out!)"), TEXT("%s (¡la hoguera se apagó!)"), TEXT("%s (il fuoco è spento!)")},
		{TEXT("On the fire: "), TEXT("En el fuego: "), TEXT("Sul fuoco: ")},
		{TEXT("Lantern: %s of light (resin feeds it)"), TEXT("Farol: %s de luz (la resina lo alimenta)"), TEXT("Lanterna: %s di luce (la resina la alimenta)")},
		{TEXT("Lantern empty: [E] with resin"), TEXT("Farol vacío: [E] con resina"), TEXT("Lanterna vuota: [E] con la resina")},
		{TEXT("Campfire out: [E] with wood to light it"), TEXT("Hoguera apagada: [E] con leña para encenderla"), TEXT("Falò spento: [E] con la legna per accenderlo")},
		{TEXT("Campfire: %s of fire   [K] Cook"), TEXT("Hoguera: %s de fuego   [K] Cocinar"), TEXT("Falò: %s di fuoco   [K] Cucina")},
		{TEXT("It's too dark... The cold of the night creeps in. Go back to the light, or light a torch."), TEXT("Está demasiado oscuro... El frío de la noche se cuela. Vuelve a la luz o enciende una antorcha."), TEXT("È troppo buio... Il freddo della notte ti entra dentro. Torna alla luce o accendi una torcia.")},
		{TEXT("The dark bites! Find a fire, a lantern or a torch!"), TEXT("¡La oscuridad muerde! ¡Busca un fuego, un farol o una antorcha!"), TEXT("Il buio morde! Trova un fuoco, una lanterna o una torcia!")},
		{TEXT("Your campfire is dying! Put wood on it (E) before the dark comes."), TEXT("¡Tu hoguera se apaga! Échale leña (E) antes de que llegue la oscuridad."), TEXT("Il tuo falò si sta spegnendo! Mettici legna (E) prima che arrivi il buio.")},
		{TEXT("ahead of you"), TEXT("delante de ti"), TEXT("davanti a te")},
		{TEXT("behind you"), TEXT("detrás de ti"), TEXT("dietro di te")},
		{TEXT("on your right"), TEXT("a tu derecha"), TEXT("alla tua destra")},
		{TEXT("on your left"), TEXT("a tu izquierda"), TEXT("alla tua sinistra")},
		{TEXT("very fresh"), TEXT("muy frescas"), TEXT("freschissime")},
		{TEXT("fresh"), TEXT("frescas"), TEXT("fresche")},
		{TEXT("old"), TEXT("antiguas"), TEXT("vecchie")},
		{TEXT("a night creature"), TEXT("una criatura de la noche"), TEXT("una creatura della notte")},
		{TEXT("an animal"), TEXT("un animal"), TEXT("un animale")},
		{TEXT("No tracks here. Look on the ground where the animals walk."), TEXT("Aquí no hay huellas. Mira el suelo por donde pasan los animales."), TEXT("Nessuna traccia qui. Guarda a terra dove passano gli animali.")},
		{TEXT("Claw marks of %s, %s... It is %s. Stay in the light!"), TEXT("Arañazos de %s, %s... Está %s. ¡Quédate en la luz!"), TEXT("Graffi di %s, %s... È %s. Resta nella luce!")},
		{TEXT("Old claw marks of %s. It came this close in the night..."), TEXT("Viejos arañazos de %s. Llegó hasta aquí por la noche..."), TEXT("Vecchi graffi di %s. È arrivata fin qui nella notte...")},
		{TEXT("  (It loves %s.)"), TEXT("  (Le encantan: %s.)"), TEXT("  (Adora: %s.)")},
		{TEXT("%s tracks of %s. The trail goes %s: follow the glowing prints!%s"), TEXT("Huellas %s de %s. El rastro va %s: ¡sigue las huellas que brillan!%s"), TEXT("Tracce %s di %s. La pista va %s: segui le impronte che brillano!%s")},
		{TEXT("Tracks of %s, %s. Whoever made them is gone."), TEXT("Huellas de %s, %s. Quien las hizo ya no está."), TEXT("Tracce di %s, %s. Chi le ha lasciate se n'è andato.")},
		{TEXT("I followed the tracks of %s all the way to it."), TEXT("Seguí las huellas de %s hasta encontrarlo."), TEXT("Ho seguito le tracce di %s fino in fondo.")},
		{TEXT("You found %s at the end of its trail!"), TEXT("¡Encontraste a %s al final de su rastro!"), TEXT("Hai trovato %s alla fine della sua pista!")},
		{TEXT("You lost the trail. Read the tracks again (V)."), TEXT("Perdiste el rastro. Vuelve a leer las huellas (V)."), TEXT("Hai perso la pista. Rileggi le tracce (V).")},
		{TEXT("Following the trail of %s: %d m, %s"), TEXT("Siguiendo el rastro de %s: %d m, %s"), TEXT("Sulla pista di %s: %d m, %s")},
		{TEXT("In the morning light, claw marks around the camp: a creature prowled here last night."), TEXT("Con la luz de la mañana, arañazos alrededor del campamento: una criatura rondó por aquí anoche."), TEXT("Alla luce del mattino, graffi attorno al campo: una creatura si è aggirata qui stanotte.")},
		{TEXT("In the morning light, claw marks around the camp: %d creatures prowled here last night."), TEXT("Con la luz de la mañana, arañazos alrededor del campamento: %d criaturas rondaron por aquí anoche."), TEXT("Alla luce del mattino, graffi attorno al campo: %d creature si sono aggirate qui stanotte.")},
		{TEXT("[Left] [Right] Turn the page   [J] Close"), TEXT("[Izq.] [Der.] Pasar página   [J] Cerrar"), TEXT("[Sinistra] [Destra] Gira pagina   [J] Chiudi")},
		{TEXT("New in your journal [J]: %s"), TEXT("Nuevo en tu diario [J]: %s"), TEXT("Novità nel tuo diario [J]: %s")},
		{TEXT("what %s loves"), TEXT("lo que le gusta a %s"), TEXT("cosa ama %s")},
		{TEXT("%s, tamed"), TEXT("%s, domesticado"), TEXT("%s, addomesticato")},
		{TEXT("a new recipe"), TEXT("una receta nueva"), TEXT("una nuova ricetta")},
		{TEXT("the tracks of %s"), TEXT("las huellas de %s"), TEXT("le tracce di %s")},
		{TEXT("Diary"), TEXT("Diario de a bordo"), TEXT("Diario di bordo")},
		{TEXT("Animals of the forest"), TEXT("Animales del bosque"), TEXT("Animali del bosco")},
		{TEXT("Nights"), TEXT("Las noches"), TEXT("Le notti")},
		{TEXT("Recipes"), TEXT("Recetas"), TEXT("Ricette")},
		{TEXT("Places"), TEXT("Lugares"), TEXT("Luoghi")},
		{TEXT("This forest has no faraway places. The endless world (Lvl_EndlessForest) has."), TEXT("Este bosque no tiene lugares lejanos. El mundo sin fin (Lvl_EndlessForest), sí."), TEXT("Questo bosco non ha luoghi lontani. Il mondo senza fine (Lvl_EndlessForest) sì.")},
		{TEXT("No special place found yet. Walk far: ruins, stone circles, ancient trees, old camps and cairns hide a chest each."), TEXT("Aún no has encontrado ningún lugar especial. Camina lejos: ruinas, círculos de piedras, árboles antiguos, viejos campamentos y mojones esconden cada uno un cofre."), TEXT("Nessun luogo speciale trovato. Cammina lontano: rovine, cerchi di pietre, alberi antichi, vecchi accampamenti e tumuli nascondono ognuno un forziere.")},
		{TEXT("%d places found:"), TEXT("%d lugares encontrados:"), TEXT("%d luoghi trovati:")},
		{TEXT("right here"), TEXT("aquí mismo"), TEXT("proprio qui")},
		{TEXT("%.0f m %s"), TEXT("a %.0f m %s"), TEXT("a %.0f m %s")},
		{TEXT("north"), TEXT("al norte"), TEXT("a nord")},
		{TEXT("north-east"), TEXT("al noreste"), TEXT("a nord-est")},
		{TEXT("east"), TEXT("al este"), TEXT("a est")},
		{TEXT("south-east"), TEXT("al sureste"), TEXT("a sud-est")},
		{TEXT("south"), TEXT("al sur"), TEXT("a sud")},
		{TEXT("south-west"), TEXT("al suroeste"), TEXT("a sud-ovest")},
		{TEXT("west"), TEXT("al oeste"), TEXT("a ovest")},
		{TEXT("north-west"), TEXT("al noroeste"), TEXT("a nord-ovest")},
		{TEXT("Old ruins"), TEXT("Viejas ruinas"), TEXT("Vecchie rovine")},
		{TEXT("Stone circle"), TEXT("Círculo de piedras"), TEXT("Cerchio di pietre")},
		{TEXT("Ancient tree"), TEXT("Árbol antiguo"), TEXT("Albero antico")},
		{TEXT("Abandoned camp"), TEXT("Campamento abandonado"), TEXT("Accampamento abbandonato")},
		{TEXT("Cairn"), TEXT("Mojón de piedras"), TEXT("Tumulo di pietre")},
		{TEXT("You found: %s. A chest is hidden here."), TEXT("Has encontrado: %s. Aquí hay un cofre escondido."), TEXT("Hai trovato: %s. Qui è nascosto un forziere.")},
		{TEXT("Found a place: %s."), TEXT("Encontré un lugar: %s."), TEXT("Trovato un luogo: %s.")},
		{TEXT("Forest journal"), TEXT("Diario del bosque"), TEXT("Diario del bosco")},
		{TEXT("Nothing written yet."), TEXT("Aún no hay nada escrito."), TEXT("Ancora niente di scritto.")},
		{TEXT("???   —   not met yet"), TEXT("???   —   aún no visto"), TEXT("???   —   non ancora incontrato")},
		{TEXT("met"), TEXT("visto"), TEXT("incontrato")},
		{TEXT("fed"), TEXT("alimentado"), TEXT("nutrito")},
		{TEXT("tamed"), TEXT("domesticado"), TEXT("addomesticato")},
		{TEXT("tracks read"), TEXT("huellas leídas"), TEXT("tracce lette")},
		{TEXT("trail followed"), TEXT("rastro seguido"), TEXT("pista seguita")},
		{TEXT("      Loves %s."), TEXT("      Le encantan: %s."), TEXT("      Adora: %s.")},
		{TEXT(" Awake at night, asleep in the day."), TEXT(" Despierto de noche, dormido de día."), TEXT(" Sveglio di notte, dorme di giorno.")},
		{TEXT(" Bold: charges when hungry."), TEXT(" Atrevido: embiste cuando tiene hambre."), TEXT(" Audace: carica quando ha fame.")},
		{TEXT("      Feed it or read its tracks (V) to learn its tastes."), TEXT("      Dale de comer o lee sus huellas (V) para conocer sus gustos."), TEXT("      Nutrilo o leggi le sue tracce (V) per scoprire i suoi gusti.")},
		{TEXT("Tame now: %d / %d"), TEXT("Domesticados: %d / %d"), TEXT("Addomesticati: %d / %d")},
		{TEXT("Nights survived: %d"), TEXT("Noches sobrevividas: %d"), TEXT("Notti sopravvissute: %d")},
		{TEXT("Times you fainted: %d"), TEXT("Desmayos: %d"), TEXT("Svenimenti: %d")},
		{TEXT("Tonight: %s"), TEXT("Esta noche: %s"), TEXT("Stanotte: %s")},
		{TEXT("Kinds of night lived:"), TEXT("Noches vividas:"), TEXT("Notti vissute:")},
		{TEXT("What the nights taught me:"), TEXT("Lo que me enseñaron las noches:"), TEXT("Cosa mi hanno insegnato le notti:")},
		{TEXT(" · The creatures never step into firelight. A fire eats a log every minute and a half; rain makes it burn faster."), TEXT(" · Las criaturas nunca entran en la luz del fuego. Una hoguera gasta un tronco cada minuto y medio; la lluvia la hace arder más rápido."), TEXT(" · Le creature non entrano mai nella luce del fuoco. Un fuoco consuma un ciocco ogni minuto e mezzo; la pioggia lo fa bruciare più in fretta.")},
		{TEXT(" · A lantern burns one resin a night. A torch scares the creatures away."), TEXT(" · Un farol quema una resina por noche. Una antorcha ahuyenta a las criaturas."), TEXT(" · Una lanterna brucia una resina a notte. Una torcia fa scappare le creature.")},
		{TEXT(" · In the dark, the cold bites. Hot soup keeps it away for a while."), TEXT(" · En la oscuridad, el frío muerde. Una sopa caliente lo aleja un rato."), TEXT(" · Nel buio, il freddo morde. Una zuppa calda lo tiene lontano per un po'.")},
		{TEXT(" · At home (four walls and a roof) nothing can reach me."), TEXT(" · En casa (cuatro paredes y un techo) nada puede alcanzarme."), TEXT(" · A casa (quattro muri e un tetto) niente può raggiungermi.")},
		{TEXT("   [x]  %s   —   %s   (made %d)"), TEXT("   [x]  %s   —   %s   (hecho %d)"), TEXT("   [x]  %s   —   %s   (fatto %d)")},
		{TEXT("At the fire (K):"), TEXT("En el fuego (K):"), TEXT("Al fuoco (K):")},
		{TEXT("Crafting (T):"), TEXT("Fabricación (T):"), TEXT("Fabbricazione (T):")},
		{TEXT("The camp (B):"), TEXT("El campamento (B):"), TEXT("Il campo (B):")},
		{TEXT("roast berry skewers"), TEXT("brochetas de bayas"), TEXT("spiedini di bacche")},
		{TEXT("grilled mushrooms"), TEXT("setas a la brasa"), TEXT("funghi alla griglia")},
		{TEXT("bowls of forest soup"), TEXT("cuencos de sopa del bosque"), TEXT("ciotole di zuppa del bosco")},
		{TEXT("Night %d survived! Dawn leaves you %s and 2 berries."), TEXT("¡Noche %d superada! El amanecer te deja %s y 2 bayas."), TEXT("Notte %d superata! L'alba ti lascia %s e 2 bacche.")},
		{TEXT("Your residents left a gift at the door."), TEXT("Tus vecinos dejaron un regalo en la puerta."), TEXT("I tuoi abitanti hanno lasciato un regalo alla porta.")},
		{TEXT("Your residents left %d gifts at the door."), TEXT("Tus vecinos dejaron %d regalos en la puerta."), TEXT("I tuoi abitanti hanno lasciato %d regali alla porta.")},
		{TEXT("You lie in the wet grass, still half asleep..."), TEXT("Estás tumbada en la hierba mojada, todavía medio dormida..."), TEXT("Sei sdraiata nell'erba bagnata, ancora mezza addormentata...")},
		{TEXT("Silhouette"), TEXT("Silueta"), TEXT("Silhouette")},
		{TEXT("Tall and slim"), TEXT("Alto y delgado"), TEXT("Alto e snello")},
		{TEXT("Grandma"), TEXT("Abuelita"), TEXT("Nonnina")},
		{TEXT("Child"), TEXT("Niño"), TEXT("Bambino")},
		{TEXT("Chibi"), TEXT("Chibi"), TEXT("Chibi")},
		{TEXT("Tiny chibi"), TEXT("Súper chibi"), TEXT("Super chibi")},
	};

	const TMap<FString, const FTranslation*>& Index()
	{
		static TMap<FString, const FTranslation*> Map;
		if (Map.IsEmpty())
		{
			for (const FTranslation& Entry : GTable)
			{
				Map.Add(Entry.English, &Entry);
			}
		}
		return Map;
	}
}

const TCHAR* ForestTranslateWorld(const TCHAR* English, EForestLanguage Language);

const TCHAR* ForestLanguage::Translate(const TCHAR* English, EForestLanguage Language)
{
	if (!English)
	{
		return nullptr;
	}
	if (Language != EForestLanguage::Spanish && Language != EForestLanguage::Italian)
	{
		// Portuguese, Chinese, Japanese: ForestTranslationsWorld.cpp.
		return ForestTranslateWorld(English, Language);
	}
	const FTranslation* const* Found = Index().Find(English);
	if (!Found)
	{
		return nullptr;
	}
	return Language == EForestLanguage::Spanish ? (*Found)->Spanish : Language == EForestLanguage::Italian ? (*Found)->Italian : nullptr;
}
