# Spanish voice pack: translation review

Working document for `voices/es/phrases.json`. Review it before any recording is generated with Piper.

## Columns

| Column | Meaning |
| --- | --- |
| **Lang** | **EN** = said in English with a Spanish accent. **ES** = said in Spanish from Spain. |
| **Text** | What the phrase means. |
| **Piper text** | What the Spanish Piper voice actually reads. For EN rows it is the English text respelled with Spanish spelling, so the Spanish voice produces English with a Spanish accent. Empty = same as Text. |

## Decisions

1. **Callouts in Spanish** ("uve uno", "rotación", "tren arriba", "flaps cinco"), except "Starter cutout", the call "Flight control check" and the acknowledgement of the orders "Check" (`check`, said "Chek"), which stay in English; the answers of the check are in Spanish ("todo alante"...).
2. **Checklists:** challenges and responses in English with a Spanish accent, **numbers in Spanish** ("altimeter uno cero uno tres"). There is a single set of numbers, in Spanish, used everywhere.
   - Spanish hundreds are irregular (quinientos, setecientos, novecientos), so the code will use one phrase per hundred ("cuatrocientos") instead of "digit + hundred". English gets the same new phrases ("four hundred"); they are generated with Piper, at no cost.
   - Thousands keep the aviation style digit by digit: 12,400 kg is "uno dos mil cuatrocientos".
3. **Cabin crew and dispatcher with Piper**, with the PA loudspeaker effect. Each Spanish PA is followed by the existing English recording.
4. **V-speeds in the briefing:** the FO says "uve uno". In voice mode both "uve uno" and "vi uan" are understood.
5. **"Comandante"**, never "capitán".
6. **Start of the flight:** the captain says "Pues vamos al lío".

Not to be reviewed: numbers, ICAO alphabet and runway sides. They are listed at the end for completeness.

---

## 1. Callouts (ES)

| ID | Lang | Text | Piper text |
| --- | --- | --- | --- |
| takeoff | ES | Despegue. | |
| thrustSet | ES | Empuje ajustado. | |
| eightyKnots | ES | Ochenta nudos. | |
| check | EN | Check. | Chek. |
| v1Rotate | ES | Uve uno, rotación. | |
| v1 | ES | Uve uno. | |
| rotate | ES | Rotación. | |
| positiveRate | ES | Ascenso positivo. | |
| gearUp | ES | Tren arriba. | |
| flapsOne | ES | Flaps uno. | |
| flapsFive | ES | Flaps cinco. | |
| flapsFifteen | ES | Flaps quince. | |
| flapsThirty | ES | Flaps treinta. | |
| flapsForty | ES | Flaps cuarenta. | |
| flapsUp | ES | Flaps arriba. | |
| gearDownFlapsFifteen | ES | Tren abajo, flaps quince. | |
| goAroundFlapsFifteen | ES | Motor y al aire, flaps quince. | |
| reject | ES | ¡Abortar! | |
| checkSpeed | ES | Comprueba velocidad. | |
| speedCheck | EN | Speed check. (Fenix, before the flaps readback: "Speed check, flaps uno") | Spid chek. |
| minimumsContinue | ES | A la vista, sigo. (the captain says it at the minimums, "sigo" is accepted too; the first officer answers "Check") | |
| starterCutout | EN | Starter cutout. | Estárter cátaut. |
| oneThousandToGo | ES | Mil para nivelar. | |
| localizerAlive | ES | Localizador vivo. | |
| glideslopeAlive | ES | Senda viva. | |
| oneThousand | ES | Mil pies. | |
| speedbrakesUp | ES | Aerofrenos arriba. | |
| speedbrakesNotUp | ES | Aerofrenos no arriba. | |
| reversersNormal | ES | Reversas normales. | |
| sixtyKnots | ES | Sesenta nudos. | |

## 2. Flight control check (ES)

| ID | Lang | Text | Piper text |
| --- | --- | --- | --- |
| flightControlCheck | EN | Flight control check. | Flait contról chek. |
| fullForward | ES | Todo alante. | |
| fullAft | ES | Todo atrás. | |
| fullLeft | ES | Todo a la izquierda. | |
| fullRight | ES | Todo a la derecha. | |
| neutral | ES | Neutral. | |

## 3. Checklists: titles (EN)

| ID | Lang | Text | Piper text |
| --- | --- | --- | --- |
| beforeStartChecklist | EN | Before start checklist. | Bifór estárt chéklist. |
| beforeStartChecklistComplete | EN | Before start checklist complete. | Bifór estárt chéklist complít. |
| beforeTaxiChecklist | EN | Before taxi checklist. | Bifór táxi chéklist. |
| beforeTaxiChecklistComplete | EN | Before taxi checklist complete. | Bifór táxi chéklist complít. |
| beforeTakeoffChecklist | EN | Before takeoff checklist. | Bifór téikof chéklist. |
| beforeTakeoffChecklistComplete | EN | Before takeoff checklist complete. | Bifór téikof chéklist complít. |
| afterTakeoffChecklist | EN | After takeoff checklist. | Áfter téikof chéklist. |
| afterTakeoffChecklistComplete | EN | After takeoff checklist complete. | Áfter téikof chéklist complít. |
| descentChecklist | EN | Descent checklist. | Disént chéklist. |
| descentChecklistComplete | EN | Descent checklist complete. | Disént chéklist complít. |
| approachChecklist | EN | Approach checklist. | Apróuch chéklist. |
| approachChecklistComplete | EN | Approach checklist complete. | Apróuch chéklist complít. |
| landingChecklist | EN | Landing checklist. | Lánding chéklist. |
| landingChecklistComplete | EN | Landing checklist complete. | Lánding chéklist complít. |
| shutdownChecklist | EN | Shutdown checklist. | Chátdaun chéklist. |
| shutdownChecklistComplete | EN | Shutdown checklist complete. | Chátdaun chéklist complít. |
| secureChecklist | EN | Secure checklist. | Sikiúr chéklist. |
| secureChecklistComplete | EN | Secure checklist complete. | Sikiúr chéklist complít. |

## 4. Checklists: items (EN)

| ID | Lang | Text | Piper text |
| --- | --- | --- | --- |
| clFlightDeckDoor | EN | Flight deck door? | ¿Flait dek dor? |
| clFuel | EN | Fuel? | ¿Fiúel? |
| clPressurizationModeSelector | EN | Pressurization mode selector? | ¿Presuraiséison moud seléctor? |
| clFlightInstruments | EN | Flight instruments? | ¿Flait ínstruments? |
| clParkingBrake | EN | Parking brake? | ¿Párking breik? |
| clFuelControlSwitches | EN | Fuel control switches? | ¿Fiúel contról suíches? |
| clGenerators | EN | Generators? | ¿Yeneréitors? |
| clProbeHeat | EN | Probe heat? | ¿Proub jit? |
| clAntiIce | EN | Anti-ice? | ¿Ánti ais? |
| clIsolationValve | EN | Isolation valve? | ¿Aisoléison valf? |
| clEngineStartSwitches | EN | Engine start switches? | ¿Ényin estárt suíches? |
| clRecall | EN | Recall? | ¿Ricól? |
| clAutobrake | EN | Autobrake? | ¿Ótobreik? |
| clEngineStartLevers | EN | Engine start levers? | ¿Ényin estárt lívers? |
| clFlightControls | EN | Flight controls? | ¿Flait contróls? |
| clGroundEquipment | EN | Ground equipment? | ¿Graund ecuípment? |
| clFlaps | EN | Flaps? | ¿Flaps? |
| clStabilizerTrim | EN | Stabilizer trim? | ¿Estéibilaiser trim? |
| clEngineBleeds | EN | Engine bleeds? | ¿Ényin blids? |
| clPacks | EN | Packs? | ¿Paks? |
| clLandingGear | EN | Landing gear? | ¿Lánding guíar? |
| clPressurization | EN | Pressurization? | ¿Presuraiséison? |
| clLandingData | EN | Landing data? | ¿Lánding déita? |
| clApproachBriefing | EN | Approach briefing? | ¿Apróuch brífing? |
| clAltimeters | EN | Altimeters? | ¿Altímiters? |
| clSpeedbrake | EN | Speedbrake? | ¿Espídbreik? |
| clFuelPumps | EN | Fuel pumps? | ¿Fiúel pamps? |
| clHydraulicPanel | EN | Hydraulic panel? | ¿Jaidrólik pánel? |
| clWeatherRadar | EN | Weather radar? | ¿Uéder réidar? |
| clIrs | EN | I R S switches? | ¿Ai ar es suíches? |
| clEmergencyExitLights | EN | Emergency exit lights? | ¿Emeryensi éksit laits? |
| clWindowHeat | EN | Window heat? | ¿Uíndou jit? |

## 5. Checklists: responses and values (EN)

| ID | Lang | Text | Piper text |
| --- | --- | --- | --- |
| respClosedAndLocked | EN | Closed and locked. | Clóust an lokt. |
| respAuto | EN | Auto. | Óto. |
| respSet | EN | Set. | Set. |
| respCutoff | EN | Cutoff. | Cátof. |
| respOn | EN | On. | On. |
| respOff | EN | Off. | Of. |
| respContinuous | EN | Continuous. | Contíniuos. |
| respChecked | EN | Checked. | Chekt. |
| respRto | EN | R T O. | Ar ti óu. |
| respIdleDetent | EN | Idle detent. | Áidel ditént. |
| respClear | EN | Clear. | Clíar. |
| respUpAndOff | EN | Up and off. | Ap an of. |
| respUpNoLights | EN | Up, no lights. | Ap, nou laits. |
| respCompleted | EN | Completed. | Complíted. |
| respArmed | EN | Armed. | Armd. |
| respDown | EN | Down. | Daun. |
| respUp | EN | Up. | Ap. |
| respReleased | EN | Released. | Rilíst. |
| respMax | EN | Max. | Max. |
| kilograms | EN | kilos, | kilos, |
| pumpsOn | EN | pumps on. | pamps on. |
| heading | EN | Heading | Jéding |
| altimeter | EN | altimeter | altímiter |
| flaps | EN | Flaps | Flaps |
| greenLight | EN | green light. | grin lait. |
| vref | EN | Vee ref | Vi ref |
| minimums | ES | mínimos | |
| pleaseCheck | EN | Please check. | Plis chek. |

## 6. Briefing (ES)

| ID | Lang | Text | Piper text |
| --- | --- | --- | --- |
| brReadyDeparture | ES | ¿Listo para el briefing de salida? | ¿Listo para el brífin de salida? |
| brReadyApproach | ES | ¿Listo para el briefing de aproximación? | ¿Listo para el brífin de aproximación? |
| goAhead | ES | Adelante. | |
| brRunway | ES | Pista | |
| brSid | ES | Salida | |
| brInitialAltitude | ES | Ascenso inicial | |
| brFlaps | ES | Flaps de despegue | |
| brVOne | ES | Uve uno | |
| brVR | ES | Uve erre | |
| brVTwo | ES | Uve dos | |
| brTakeoffThrust | ES | Empuje de despegue | |
| brAutobrake | ES | Autobrake | Ótobreik |
| brEngineFailure | ES | Procedimiento en caso de fallo de motor | |
| brThreats | ES | Amenazas | |
| brAsDiscussed | ES | según lo comentado. | |
| brApproach | ES | Aproximación | |
| apIls | ES | ILS | I ele ese |
| apRnav | ES | RNAV | Erre nav |
| apVor | ES | VOR | Vor |
| apLoc | ES | Localizador | |
| apNdb | ES | NDB | Ene de be |
| apVisual | ES | Visual | |
| brMinimums | ES | Mínimos | |
| brLandingFlaps | ES | Flaps de aterrizaje | |
| brVref | ES | Uve ref | |
| brGoAroundAltitude | ES | Altitud de motor y al aire | |
| brAnyQuestions | ES | ¿Alguna pregunta? | |
| noQuestions | ES | Ninguna pregunta. | |
| brDepartureCompleted | ES | Briefing de salida completado. | Brífin de salida completado. |
| brApproachCompleted | ES | Briefing de aproximación completado. | Brífin de aproximación completado. |

## 7. Crew conversation (ES)

| ID | Lang | Text | Piper text |
| --- | --- | --- | --- |
| letsGetStarted | ES | Pues vamos al lío. | |
| okay | ES | ¡Vale! | |
| walkaroundGoingOut | ES | Salgo a hacer la inspección exterior. | |
| walkaroundBack | ES | Ya estoy por aquí. Inspección completa y sin novedades. | |
| packsOn | ES | Packs a on. | Paks a on. |
| startEngineOne | ES | Arrancamos el motor uno. | |
| startEngineTwo | ES | Arrancamos el motor dos. | |
| clearLeft | ES | Libre por la izquierda. | |
| clearRight | ES | Libre por la derecha. | |
| taxiLightsOff | ES | Luces de rodaje fuera. | |
| paSeatsForTakeoff | ES | Tripulación de cabina, entrando en pista para despegue. | |
| paSeatsForLanding | ES | Tripulación de cabina, preparados para el aterrizaje. | |
| foLandingTwoMinutes | ES | Tripulación de cabina, aterrizaje en dos minutos. | |
| boardingApproved | ES | Sí, adelante con el embarque. | |
| cabinSecure | ES | Cabina asegurada. | |
| thankYou | ES | Gracias. | |
| foThanks | ES | Gracias. | |
| thanksSeeYou | ES | Gracias, hasta luego. | |

## 8. Dispatcher (ES, Piper or pending)

| ID | Lang | Text |
| --- | --- | --- |
| dispatcherLoadSheet | ES | Muy buenas, comandante, por aquí traigo la hoja de carga. ¿Me echa una firmita? |
| dispatcherThanks | ES | Gracias, comandante. Que tenga buen vuelo. |

## 9. Cabin crew (ES, Piper with PA effect or pending)

Interphone lines (no effect):

| ID | Lang | Text |
| --- | --- | --- |
| attendantCabinReady | ES | Comandante, la cabina está lista. ¿Podemos empezar el embarque? |
| attendantDoorsArmed | ES | Rampas armadas, crosscheck OK. (Piper: Rampas armadas, croschek, okéi.) |
| attendantCabinSecure | ES | Chicos, cabina asegurada. |

PA lines (loudspeaker effect):

| ID | Lang | Text |
| --- | --- | --- |
| attendantDoorsArm | ES | Tripulación de cabina, puertas y rampas. |
| attendantBoardingWelcome | ES | Señoras y señores, bienvenidos a bordo. Por favor, consulten su tarjeta de embarque para localizar su número de asiento y ocúpenlo lo antes posible, dejando el pasillo libre para los pasajeros que vienen detrás. El equipaje de mano pequeño puede colocarse en los compartimentos superiores o bajo el asiento delantero. Si están sentados junto a una salida de emergencia, un miembro de la tripulación hablará con ustedes en breve. Si necesitan ayuda, no duden en pedírnosla. Gracias por su colaboración y les deseamos un feliz vuelo. |
| attendantSafetyDemo | ES | Señoras y señores, les rogamos su atención. A continuación les mostraremos las medidas de seguridad de este avión. Les rogamos que presten atención aunque viajen con frecuencia, ya que las medidas de seguridad y la posición de las salidas varían de un avión a otro. En primer lugar, el cinturón de seguridad. Abróchenlo bajo y ajustado sobre las caderas. Para abrocharlo, introduzcan la pieza metálica en la hebilla. Para soltarlo, levanten la tapa de la hebilla. Deben llevar el cinturón abrochado siempre que la señal de cinturones esté encendida, y les recomendamos que lo mantengan abrochado mientras estén sentados, aunque la señal esté apagada. Para el despegue y el aterrizaje, el respaldo de su asiento debe estar en posición vertical, la mesa plegada y bloqueada y las cortinillas de las ventanillas subidas. Coloquen su equipaje de mano en los compartimentos superiores o bajo el asiento delantero, y mantengan los pasillos y las salidas despejados en todo momento. Este avión dispone de ocho salidas de emergencia: dos puertas en la parte delantera de la cabina, dos en la parte trasera y cuatro salidas sobre las alas, dos a cada lado. Tómense un momento para localizar la salida más cercana, teniendo en cuenta que puede estar detrás de ustedes. Cuenten las filas que hay entre su asiento y esa salida, para poder encontrarla a oscuras o con humo. En caso de emergencia, unas luces en el suelo les guiarán hasta las salidas. Síganlas y sigan las instrucciones de la tripulación. Si están sentados junto a una salida sobre el ala, lean las instrucciones de la tarjeta de seguridad. Si no pueden o no desean ayudar en caso de emergencia, comuníquenselo ahora a un miembro de la tripulación. Si la presión de la cabina disminuye, caerán automáticamente máscaras de oxígeno del panel situado sobre su asiento. Tiren de la máscara hacia ustedes, colóquenla firmemente sobre la nariz y la boca y respiren con normalidad. Ajústense la cinta elástica alrededor de la cabeza. Aunque la bolsa no se infle, el oxígeno está fluyendo. Colóquense su máscara antes de ayudar a otras personas, incluidos los niños. Su chaleco salvavidas se encuentra bajo su asiento. En el improbable caso de un aterrizaje en el agua, sáquenlo, pásenlo por la cabeza y ajústense las cintas alrededor de la cintura. Tiren de las cintas para ajustarlo. No inflen el chaleco dentro del avión. Ínflenlo solo cuando estén fuera, tirando con fuerza de las dos lengüetas rojas. Si se les indica que adopten la posición de seguridad para un aterrizaje de emergencia, inclínense hacia delante todo lo posible, apoyen la cabeza contra el asiento delantero o sobre las rodillas, cúbranse la cabeza con las manos y mantengan los pies apoyados en el suelo. Si tenemos que evacuar el avión, dejen todas sus pertenencias, incluido el equipaje de mano, y diríjanse rápidamente a la salida más cercana. Este es un vuelo de no fumadores. No está permitido fumar en ninguna parte del avión, incluidos los aseos, y esto incluye los cigarrillos electrónicos. Los aseos disponen de detectores de humo, y manipularlos está prohibido por la ley. Por favor, pongan sus teléfonos móviles y demás dispositivos electrónicos portátiles en modo avión. Los ordenadores portátiles y otros dispositivos grandes deben guardarse durante el despegue y el aterrizaje. Encontrarán toda esta información en la tarjeta de seguridad del bolsillo del asiento delantero. Por favor, léanla antes del despegue. Si tienen alguna pregunta, consulten a un miembro de la tripulación. Gracias por su atención y les deseamos un feliz vuelo. |
| attendantDimLights | ES | Señoras y señores, vamos a atenuar las luces de la cabina para el despegue. Por favor, asegúrense de que llevan el cinturón abrochado. Gracias. |
| attendantSeatbeltAdvice | ES | Señoras y señores, el comandante ha apagado la señal de cinturones. Ya pueden moverse por la cabina, aunque les recomendamos que mantengan el cinturón abrochado mientras estén sentados, por si encontramos turbulencias inesperadas. Tengan cuidado al abrir los compartimentos superiores, ya que el equipaje puede haberse desplazado durante el vuelo. Gracias. |
| attendantServiceStart | ES | Señoras y señores, en breve comenzaremos nuestro servicio a bordo. La tripulación pasará por la cabina para ofrecerles algo de beber y de comer. Gracias por su paciencia. |
| attendantDescent | ES | Señoras y señores, hemos iniciado el descenso. Por favor, vuelvan a sus asientos y abróchense el cinturón. Asegúrense de que el respaldo de su asiento está en posición vertical, la mesa plegada y bloqueada y la cortinilla de la ventanilla subida. Los dispositivos electrónicos portátiles deben estar en modo avión y los de mayor tamaño, guardados. Les informamos de que los aseos ya están cerrados. Tripulación de cabina, preparen la cabina para el aterrizaje. Gracias. |
| attendantArrivalWelcome | ES | Señoras y señores, bienvenidos a su destino. Por su seguridad, permanezcan sentados con el cinturón abrochado hasta que el avión se haya detenido por completo y se haya apagado la señal de cinturones. Tengan cuidado al abrir los compartimentos superiores, ya que el equipaje puede haberse desplazado durante el vuelo, y no olviden llevarse todas sus pertenencias. Si tienen un vuelo de conexión, encontrarán la información en las pantallas de la terminal y en los mostradores de tránsito. En nombre de toda la tripulación, gracias por volar con nosotros. Esperamos volver a verles pronto. |

## 10. For completeness (no review needed)

- **Numbers (Spanish, used everywhere):** cero, uno, dos, tres, cuatro, cinco, seis, siete, ocho, nueve; mil; nivel de vuelo; pies; coma.
- **Hundreds (new phrases, also in English):** cien, doscientos, trescientos, cuatrocientos, quinientos, seiscientos, setecientos, ochocientos, novecientos.
- **Runway sides:** izquierda, derecha, centro.
- **ICAO alphabet (Spanish accent):** Alfa, Bravo, Charli, Delta, Eco, Fóxtrot, Golf, Jotél, India, Yúliet, Kilo, Lima, Maik, Nouvémber, Óscar, Papa, Kebék, Rómeo, Siera, Tango, Iúniform, Víctor, Uíski, Éksrei, Iánki, Zulú.

## 11. 0.7.0 Airbus lines (Fenix A32X)

New lines for the Airbus crew, to review before the Spanish recordings are generated (none exist yet: a missing recording is logged once and the line is silent, nothing breaks). The English recordings are generated. Lines that keep the same id as the 737 (V1, rotate, thrust set, gear up, flaps one, takeoff, checklist words such as "Set", "Checked", "Armed") are not repeated here.

Rules applied: callouts in Spanish from Spain, "comandante" never "capitán"; checklist requests, challenges and responses in English with a Spanish accent (the **speak** column is what the Spanish voice reads, `recognize` is `en`).

### 11.1 Callouts and orders (Spanish)

Decided by the user (2026-12-10): "Reverse green", "Pitch, pitch" / "Bank, bank" and "Decel" stay in English with a Spanish accent (also their "No ..." forms); "Tren abajo" stays Spanish.

| id | English | Spanish text | speak (if different) |
| --- | --- | --- | --- |
| positiveClimb | Positive climb. | Ascenso positivo. |  |
| oneHundredKnots | One hundred knots. | Cien nudos. |  |
| flapsTwo | Flaps two. | Flaps dos. |  |
| flapsThree | Flaps three. | Flaps tres. |  |
| flapsFull | Full flaps. | Full flaps. | Ful flaps. |
| flapsZero | Flaps zero. | Flaps cero. |  |
| gearDown | Gear down. | Tren abajo. |  |
| goAroundFlaps | Go around, flaps. | Motor y al aire, flaps. |  |
| stop | Stop. | ¡Stop! | ¡Estop! |
| spoilers | Spoilers. | Spoilers. | Espóilers. |
| noSpoilers | No spoilers. | Sin spoilers. | Sin espóilers. |
| reverseGreen | Reverse green. | Reverse green. | Riverse grin. |
| noReverse | No reverse. | No reverse. | Nou riverse. |
| decel | Decel. | Decel. | Dísel. |
| noDecel | No decel. | No decel. | Nou dísel. |
| seventyKnots | Seventy knots. | Setenta nudos. |  |
| pitchPitch | Pitch, pitch. | Pitch, pitch. | Pich, pich. |
| bankBank | Bank, bank. | Bank, bank. | Banc, banc. |
| tenThousandChecks | Ten thousand feet checks. | Diez mil pies, comprobaciones. |  |
| tenThousandFeet | Ten thousand feet. | Diez mil pies. |  |
| fullUp | Full up. | Todo arriba. |  |
| fullDown | Full down. | Todo abajo. |  |
| fmaManFlexSrsRunway | Man flex, S R S, runway, autothrust blue. | Man flex, S R S, runway, autothrust blue. | Man fleks, es ar es, ráunuei, ótozrast blu. |
| fmaManTogaSrsRunway | Man toga, S R S, runway, autothrust blue. | Man toga, S R S, runway, autothrust blue. | Man tóuga, es ar es, ráunuei, ótozrast blu. |

### 11.2 Checklist lines (English with a Spanish accent)

| id | English | Spanish text | speak |
| --- | --- | --- | --- |
| beforeStartDownToLine | Before start checklist, down to the line. | Before start checklist, down to the line. | Bifór estárt chéklist, daun tu de láin. |
| beforeStartBelowLine | Before start checklist, below the line. | Before start checklist, below the line. | Bifór estárt chéklist, bilóu de láin. |
| beforeStartDownToLineComplete | Before start, down to the line, complete. | Before start, down to the line, complete. | Bifór estárt, daun tu de láin, complít. |
| beforeTakeoffDownToLine | Before takeoff checklist, down to the line. | Before takeoff checklist, down to the line. | Bifór téikof chéklist, daun tu de láin. |
| beforeTakeoffBelowLine | Before takeoff checklist, below the line. | Before takeoff checklist, below the line. | Bifór téikof chéklist, bilóu de láin. |
| beforeTakeoffDownToLineComplete | Before takeoff, down to the line, complete. | Before takeoff, down to the line, complete. | Bifór téikof, daun tu de láin, complít. |
| clCockpitPrep | Cockpit preparation? | Cockpit preparation? | ¿Cócpit preparéishon? |
| clSigns | Signs? | Signs? | ¿Sáins? |
| clAdirs | ADIRS? | ADIRS? | ¿Éidirs? |
| clFuelQuantity | Fuel quantity? | Fuel quantity? | ¿Fiúel cuántiti? |
| clTakeoffData | Takeoff data? | Takeoff data? | ¿Téikof déita? |
| clBaroRef | Baro reference? | Baro reference? | ¿Báro réferens? |
| clWindowsDoors | Windows and doors? | Windows and doors? | ¿Uíndous and dórs? |
| clBeacon | Beacon? | Beacon? | ¿Bícon? |
| clThrustLevers | Thrust levers? | Thrust levers? | ¿Zrast lévers? |
| clBriefing | Briefing? | Briefing? | ¿Brífing? |
| clFlapSetting | Flap setting? | Flap setting? | ¿Flap séting? |
| clTakeoffSpeeds | Takeoff speeds and thrust? | Takeoff speeds and thrust? | ¿Téikof espíids and zrast? |
| clAtc | ATC? | ATC? | ¿Éi ti sí? |
| clEcamMemo | ECAM memo? | ECAM memo? | ¿Ícam mémo? |
| clCabinCrew | Cabin crew? | Cabin crew? | ¿Cábin crú? |
| clTakeoffRunway | Takeoff runway? | Takeoff runway? | ¿Téikof ránuei? |
| clSpoilers | Spoilers? | Spoilers? | ¿Espóilers? |
| clToConfig | T.O. config? | T.O. config? | ¿Ti ou cónfig? |
| clTcas | TCAS? | TCAS? | ¿Tícas? |
| clEngineMode | Engine mode selector? | Engine mode selector? | ¿Énchin mód selector? |
| clEcamStatus | ECAM status? | ECAM status? | ¿Ícam estátus? |
| clSeatBelts | Seat belts? | Seat belts? | ¿Sít bélts? |
| clMinimum | Minimum? | Minimum? | ¿Mínimum? |
| clAthr | Autothrust? | Autothrust? | ¿Ótozrast? |
| clApuBleed | APU bleed? | APU bleed? | ¿Éi piú blíd? |
| clEngines | Engines? | Engines? | ¿Énchins? |
| clExtLights | Exterior lights? | Exterior lights? | ¿Ekstíriar láits? |
| clParkBrakeChocks | Parking brake and chocks? | Parking brake and chocks? | ¿Párking breik and chocs? |
| clOxygen | Oxygen? | Oxygen? | ¿Óksiyen? |
| clApuBattery | APU and batteries? | APU and batteries? | ¿Éi piú and báteris? |
| respNav | Nav. | Nav. | Nav. |
| respIdle | Idle. | Idle. | Áidl. |
| respAsRequired | As required. | As required. | As ricuáird. |
| respClosed | Closed. | Closed. | Clóusd. |
| respConfirmed | Confirmed. | Confirmed. | Confírmd. |
| respTakeoffNoBlue | Takeoff no blue. | Takeoff no blue. | Téikof nou blu. |
| respAdvised | Advised. | Advised. | Adváisd. |
| respNormal | Normal. | Normal. | Nórmal. |
| respTaRa | TA RA. | TA RA. | Ti éi ar éi. |
| respRetracted | Retracted. | Retracted. | Retráctid. |
| respLandingNoBlue | Landing no blue. | Landing no blue. | Lánding nou blu. |
| respLow | Low. | Low. | Lou. |
| respMedium | Medium. | Medium. | Mídium. |
| respSpeed | Speed. | Speed. | Espíid. |
| confOnePlusF | Config one plus F. | Config one plus F. | Cónfig uan plas ef. |
| confTwo | Config two. | Config two. | Cónfig tu. |
| confThree | Config three. | Config three. | Cónfig zri. |
| confFull | Config full. | Config full. | Cónfig ful. |


### 11.3 Briefing labels (Fenix A32X departure and arrival briefings, Spanish)

Labels read by the pilot flying in the briefing, followed by the value (runway, conf, speeds ... with the shared phrases of the 737 briefing). Open choice: "Packs" (alternative: "Aire acondicionado").

| id | English | Spanish text | speak (if different) |
| --- | --- | --- | --- |
| brConf | Configuration | Configuración |  |
| brFlex | Flex | Flex |  |
| brToga | Toga | Toga |  |
| brPacks | Packs | Packs |  |
| brVapp | Vee app | Uve app |  |
| brTransitionAltitude | Transition altitude | Altitud de transición |  |

| parkingChecklist | Parking checklist. | Parking checklist. | Párkin chéklist. |
| parkingChecklistComplete | Parking checklist complete. | Parking checklist complete. | Párkin chéklist complít. |


## 12. Autopilot orders by voice (FCU / MCP readbacks)

Readbacks of the first officer after he sets an order of the captain on the FCU (Airbus) or the MCP (Boeing), composed with the number phrases: "Rumbo dos siete cero fijado", "Altitud cinco mil fijado", "Nivel de vuelo uno dos cero fijado" (numFlightLevel), "Velocidad dos cinco cero fijado", "Mach punto siete ocho fijado", "Velocidad vertical menos mil fijado". The mode names are English with a Spanish accent (what the FMA says; the captain says them in English too): the **speak** column is what the Spanish voice reads, `recognize` is `en`. The Spanish suffix "fijado" (set) is open: alternatives "puesto", "listo". Piper only (no ElevenLabs).

| id | English | Spanish text | speak (if different) |
| --- | --- | --- | --- |
| afHeading | Heading | Rumbo |  |
| afAltitude | Altitude | Altitud |  |
| afSpeed | Speed | Velocidad |  |
| afMach | Mach | Mach | Mac |
| afVerticalSpeed | Vertical speed | Velocidad vertical |  |
| afPoint | point | punto |  |
| afMinus | minus | menos |  |
| afPlus | plus | más |  |
| afSet | set | fijado |  |
| afEngaged | engaged | Engaged | Enguéiyd |
| afLnav | L nav | L nav | El nav |
| afVnav | V nav | V nav | Vi nav |
| afLevelChange | Level change | Level change | Lével chéinch |
| afHeadingSelect | Heading select | Heading select | Jéding silect |
| afVerticalSpeedMode | V S | V S | Vi es |
| afApproach | Approach | Approach | Aprouch |
| afLocalizer | Localizer | Localizer | Lóucalaiser |
| afAutopilot | Autopilot | Autopilot | Ótopailot |
| afAutopilotOne | Autopilot one | Autopilot one | Ótopailot uan |
| afAutopilotTwo | Autopilot two | Autopilot two | Ótopailot tu |
| afAutothrottle | Autothrottle | Autothrottle | Ótozrotl |
| afManagedSpeed | Managed speed | Managed speed | Mánayd espíid |
| afSelectedSpeed | Selected speed | Selected speed | Siléctid espíid |
| afManagedHeading | Managed heading | Managed heading | Mánayd jéding |
| afSelectedHeading | Selected heading | Selected heading | Siléctid jéding |
| afManagedAltitude | Managed altitude | Managed altitude | Mánayd áltitiud |
| afOpenClimb | Open climb | Open climb | Óupen cláim |
| afOpenDescent | Open descent | Open descent | Óupen disént |
| afExpedite | Expedite | Expedite | Ékspedait |

## 13. Transition (Fenix A32X)

New lines of the first officer when the aircraft passes the transition altitude (climb) and the transition level (descent), and the transition level of the arrival briefing. Said with the number phrases and the existing `afSet` ("fijado"): "Transición. Estándar fijado.", "Transición. QNH uno cero uno tres fijado.", "Transición. Altímetro dos nueve nueve dos fijado." (inHg). Open decision: "fijado" or "puesto" (as in section 12); "Estándar" or "Standard". Piper only (no ElevenLabs).

| id | English | Spanish text | speak (if different) |
| --- | --- | --- | --- |
| transitionStandardSet | Transition. Standard set. | Transición. Estándar fijado. |  |
| transitionQnh | Transition. QNH | Transición. QNH | Transición. Cu ene ache |
| transitionAltimeter | Transition. Altimeter | Transición. Altímetro |  |
| brTransitionLevel | Transition level | Nivel de transición |  |

## 14. SOP checklists, brake check (Fenix A32X, Airbus SOP of the operator)

New checklist titles, challenges and responses of the restructured checklists (COCKPIT PREPARATION, BEFORE START, AFTER START, TAXI, LINE-UP, AFTER LANDING, SECURING THE AIRCRAFT) and the brake check callouts. As with the other checklists the Spanish text is the English phrase and "speak" is its respelling with a Spanish accent (the checklists are said in English with Spanish voices); "Brake check" and "Pressure zero" are English with accent too. "unitPercent" is the only Spanish-language unit ("por ciento"), said after the pitch trim value read with the Spanish numbers. Removed (no module uses them any more): beforeStartDownToLine, beforeStartBelowLine, beforeTakeoffDownToLine, beforeTakeoffBelowLine (and their complete lines), clApuBattery, clApuBleed, clAtc, clAthr, clBriefing, clCabinCrew, clCockpitPrep, clEngineMode, clParkBrakeChocks, clSigns, clSpoilers, clTakeoffSpeeds, clThrustLevers, clToConfig, clWindowsDoors, respAdvised, respIdle, respRetracted, respSpeed.

| id | English | Spanish text | speak |
| --- | --- | --- | --- |
| cockpitPreparationChecklist | Cockpit preparation checklist. | Cockpit preparation checklist. | Cókpit preparéishon chéklist. |
| cockpitPreparationChecklistComplete | Cockpit preparation checklist complete. | Cockpit preparation checklist complete. | Cókpit preparéishon chéklist complít. |
| afterStartChecklist | After start checklist. | After start checklist. | Áfter estárt chéklist. |
| afterStartChecklistComplete | After start checklist complete. | After start checklist complete. | Áfter estárt chéklist complít. |
| taxiChecklist | Taxi checklist. | Taxi checklist. | Táxi chéklist. |
| taxiChecklistComplete | Taxi checklist complete. | Taxi checklist complete. | Táxi chéklist complít. |
| lineUpChecklist | Line-up checklist. | Line-up checklist. | Láin-ap chéklist. |
| lineUpChecklistComplete | Line-up checklist complete. | Line-up checklist complete. | Láin-ap chéklist complít. |
| afterLandingChecklist | After landing checklist. | After landing checklist. | Áfter lándin chéklist. |
| afterLandingChecklistComplete | After landing checklist complete. | After landing checklist complete. | Áfter lándin chéklist complít. |
| securingTheAircraftChecklist | Securing the aircraft checklist. | Securing the aircraft checklist. | Sekiúrin di érkraft chéklist. |
| securingTheAircraftChecklistComplete | Securing the aircraft checklist complete. | Securing the aircraft checklist complete. | Sekiúrin di érkraft chéklist complít. |
| clAcceptance | Aircraft acceptance? | Aircraft acceptance? | ¿Érkraft akséptans? |
| clWindows | Windows? | Windows? | ¿Uíndous? |
| clPed | PED? | PED? | ¿Pi í di? |
| clDoors | Doors? | Doors? | ¿Dors? |
| clPitchTrim | Pitch trim? | Pitch trim? | ¿Pich trim? |
| clRudderTrim | Rudder trim? | Rudder trim? | ¿Ráder trim? |
| clFma | FMA? | FMA? | ¿Ef em éi? |
| clRadarPredWs | Radar and predictive windshear? | Radar and predictive windshear? | ¿Réidar an predíctiv uíndshir? |
| clEfb | EFB? | EFB? | ¿I ef bi? |
| clCabin | Cabin? | Cabin? | ¿Cábin? |
| clGoAroundAltitude | Go around altitude? | Go around altitude? | ¿Gou aráund áltitiud? |
| clYElecPump | Y elec pump? | Y elec pump? | ¿Yélou eléctrik pamp? |
| clBatteries | Batteries? | Batteries? | ¿Báteris? |
| respFlightMode | Flight mode. | Flight mode. | Fláit moud. |
| respClosedAndArmed | Closed and armed. | Closed and armed. | Clóusd and ármd. |
| respBalanced | Balanced. | Balanced. | Bálanst. |
| respQnh | QNH. | QNH. | Kiú en éich. |
| respEnginesOn | Engines on. | Engines on. | Énchins on. |
| respEnginesAndWingsOn | Engines on, wings on. | Engines on, wings on. | Énchins on, uíns on. |
| respSecuredForTakeoff | Secured for takeoff. | Secured for takeoff. | Sekiúrd for téikof. |
| respSecuredForLanding | Secured for landing. | Secured for landing. | Sekiúrd for lándin. |
| respStowedDisconnected | Stowed and disconnected. | Stowed and disconnected. | Stóud and discunéctid. |
| respWingLightsOn | Wing lights on. | Wing lights on. | Uín láits on. |
| brakeCheck | Brake check. | Brake check. | Bréik chek. |
| pressureZero | Pressure zero. | Pressure zero. | Préchur síro. |
| unitPercent | percent | por ciento |  |
