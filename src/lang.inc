// ---------------------------------------------------------------- the menu's languages (dev.32)
// English (the source's own strings) or Russian (Language, P_LANG). Every text here is UTF-8 (the build: /utf-8); the
// menu draws it as UTF-16 (TextOutW). Per setting (by its key): its Russian label and a few words on what it does, in
// both languages (lang_p1.inc, lang_p2.inc); the menu's other words (sections, sub-headings, choices, keys) by their
// English text (kUi). Missing: the English kept.

struct LangRow { const char* key; const char* ru; const char* help; const char* ruHelp; };
static const LangRow kLang[] = {
#include "lang_p1.inc"
#include "lang_p2.inc"
};
static const int kLangN = sizeof(kLang) / sizeof(kLang[0]);

struct UiRow { const char* en; const char* ru; };
static const UiRow kUi[] = {
    // the sections
    { "SUN & MOON (time of day)", "СОЛНЦЕ И ЛУНА (время суток)" }, { "SKY & CLOUDS", "НЕБО И ОБЛАКА" }, { "WEATHER", "ПОГОДА" },
    { "SHADOWS", "ТЕНИ" }, { "AMBIENT OCCLUSION & BOUNCE LIGHT", "ЗАТЕНЕНИЕ И ОТРАЖЁННЫЙ СВЕТ" },
    { "AIR (haze, light shafts, sun glow)", "ВОЗДУХ (дымка, лучи, сияние)" }, { "REFLECTIONS", "ОТРАЖЕНИЯ" },
    { "WET ROADS & PUDDLES", "МОКРЫЕ ДОРОГИ И ЛУЖИ" }, { "MATERIALS (relief, parallax, lighting)", "МАТЕРИАЛЫ (рельеф, параллакс, свет)" },
    { "STREET LAMPS (night)", "ФОНАРИ (ночь)" }, { "CAR LIGHTS", "ФАРЫ" }, { "RAIN EFFECTS", "ДОЖДЬ" },
    { "WIND & SEASON", "ВЕТЕР И СЕЗОН" }, { "COLOUR (look)", "ЦВЕТ (цветокоррекция)" },
    { "DRONE CAM (DroneCam's camera)", "DRONE CAM (камера-дрон)" },
    // the sections' hints
    { "our sun and moon cross the sky by a clock (shadows turn with them); off: the game's own sun loop",
      "наши солнце и луна идут по небу по часам (тени поворачиваются за ними); выкл: собственный цикл солнца игры" },
    { "our sky: moving clouds with their shadows, the city's glow, stars; off: the game's sky (saves the cloud pass)",
      "наше небо: плывущие облака с тенями, зарево города, звёзды; выкл: небо игры (экономит проход облаков)" },
    { "weather that changes: rain, fog, clouds, roads getting wet and drying; off: as set by hand",
      "меняющаяся погода: дождь, туман, облака, дороги мокнут и сохнут; выкл: как задано вручную" },
    { "our sun shadows: sharp near the caster, soft far, a long reach; off: the game's own (one of the costliest)",
      "наши тени от солнца: резкие у предмета, мягкие вдали, далеко видны; выкл: тени игры (один из самых дорогих)" },
    { "shade in corners and under things, light bounced off bright walls; off: flatter light",
      "тень в углах и под предметами, свет, отражённый от светлых стен; выкл: более плоский свет" },
    { "haze in the distance, shafts of sunlight, the glow round the sun; off: clear air",
      "дымка вдали, солнечные лучи, сияние вокруг солнца; выкл: прозрачный воздух" },
    { "real reflections (screen space) on wet roads, puddles, glossy floors, car paint; off: the game's own",
      "настоящие отражения (по экрану) на мокрых дорогах, лужах, глянцевых полах, краске машин; выкл: отражения игры" },
    { "roads that stay wet after rain, puddles that mirror the street; off: dry (as the game's own wetness)",
      "дороги остаются мокрыми после дождя, лужи отражают улицу; выкл: сухо (влажность игры)" },
    { "depth on roads and walls, small shadows in their bumps, the light model; off: flat as the game's",
      "объём дорог и стен, мелкие тени в неровностях, модель света; выкл: плоско, как в игре" },
    { "the city's lamps light the streets at night, with shadows; off: the game's own baked light",
      "фонари города освещают улицы ночью, с тенями; выкл: запечённый свет игры" },
    { "headlight beams in the air, soft headlight shadows, the traffic's lights on the road; off: the game's",
      "лучи фар в воздухе, мягкие тени от фар, свет фар трафика на дороге; выкл: как в игре" },
    { "falling rain, splashes, drops on the lens and on the player's car (with WEATHER: when it rains)",
      "падающий дождь, брызги, капли на объективе и на машине игрока (с ПОГОДОЙ: когда идёт дождь)" },
    { "the wind: leaves sway, the rain slants; the season: autumn's colours, fallen leaves; off: still, summer",
      "ветер: листва качается, дождь косой; сезон: осенние цвета, опавшие листья; выкл: штиль, лето" },
    { "colour grading: exposure, contrast, a film look, bloom, sharpening; off: the game's colours",
      "цветокоррекция: экспозиция, контраст, плёночный вид, свечение, резкость; выкл: цвета игры" },
    { "the chase camera as a drone (DroneCam, version.dll): its own settings, saved in DroneCam.ini at once",
      "камера погони как дрон (DroneCam, version.dll): её настройки, сразу пишутся в DroneCam.ini" },
    // the sub-headings
    { "clock", "часы" }, { "the sun", "солнце" }, { "night", "ночь" }, { "debug", "отладка" }, { "look", "вид" },
    { "quality (what it costs)", "производительность" }, { "by hand (Weather now: by hand)", "вручную (погода: вручную)" },
    { "the ground", "земля" }, { "our shadow maps", "наши карты теней" }, { "softness", "мягкость" },
    { "the game's shadow maps (when ours are off)", "карты теней игры (когда наши выкл)" }, { "contact shadows", "контактные тени" },
    { "test", "тест" }, { "ambient light", "рассеянный свет" }, { "ambient occlusion (near)", "затенение (вблизи)" },
    { "sky occlusion (large)", "затенение неба (крупное)" }, { "bounce light", "отражённый свет" }, { "by the time of day", "по времени суток" },
    { "the reflected sky", "отражённое небо" }, { "noise / sparkle (find what makes it)", "шум / искры (поиск причины)" },
    { "puddles: small mirrors", "лужи: маленькие зеркала" }, { "puddles: big, matte", "лужи: большие, матовые" },
    { "lighting model", "модель освещения" }, { "relief", "рельеф" }, { "parallax", "параллакс" }, { "shadows", "тени" },
    { "posts", "столбы" }, { "lamp groups (the map's lamps by kind)", "группы фонарей (по типам)" }, { "the player's car", "машина игрока" },
    { "traffic", "трафик" }, { "the aimed car's lights moved (fix a car model)", "сдвиг фар у машины в прицеле (правка модели)" },
    { "falling", "падающий" }, { "on the lens", "на объективе" }, { "on the car", "на машине" }, { "light", "свет" }, { "colour", "цвет" },
    { "detail", "детали" }, { "lens", "объектив" }, { "anti-aliasing (ours: FXAA, heavy)", "сглаживание (наше: FXAA, тяжёлое)" },
    { "season", "сезон" },
    { "the drone", "дрон" }, { "pilot (RealDrone)", "пилот (RealDrone)" }, { "drift", "дрифт" }, { "distance, crash", "дистанция, авария" },
    { "cop scene", "сцена с копом" }, { "nitro: the look", "нитро: картинка" }, { "nitro: the zoom", "нитро: зум" },
    { "nitro: kinds, curve", "нитро: типы, кривая" }, { "shakes", "тряска" }, { "idle camera", "камера бездействия" }, { "tail-light trails", "следы от задних фар" }, { "tyre smoke", "дым из-под колёс" }, { "nitro plate", "плашка нитро" }, { "traffic paths", "пути трафика" },
    { "photo mode (the ' key: DroneCam's free camera)", "фоторежим (клавиша ': свободная камера DroneCam)" },
    { "camera", "камера" }, { "depth of field", "глубина резкости" }, { "motion blur", "размытие в движении" }, { "screen", "экран" }, { "lightning", "молния" }, { "sound", "звук" }, { "the kinds (edit them; saved in NewLook_weather.txt)", "виды погоды (правка; сохраняются в NewLook_weather.txt)" },
    { "by the clouds (cloudiness)", "по облачности" }, { "OFF (real minutes)", "ВЫКЛ (реальные минуты)" },
    { "PHOTO (the free camera, the ' key)", "ФОТО (свободная камера, клавиша ')" },
    { "the free camera (' key) as a photo camera: time stops, the HUD hides, a panel shows the values; depth of field and motion blur. Keys: ESDF move, R / Space up, A down, the wheel speed, Ctrl+E / D zoom, Ctrl+S / F roll, G time",
      "свободная камера (клавиша ') как фотокамера: время останавливается, интерфейс прячется, панель показывает значения; глубина резкости и размытие в движении. Клавиши: ESDF движение, R / Пробел вверх, A вниз, колёсико скорость, Ctrl+E / D зум, Ctrl+S / F крен, G время" },
    // choices
    { "ON", "ВКЛ" }, { "OFF", "ВЫКЛ" }, { "custom", "свой" }, { "Low", "Низкие" }, { "Medium", "Средние" }, { "High", "Высокие" }, { "Ultra", "Ультра" }, { "Extreme", "ЗАПРЕДЕЛЬНЫЕ" },
    { "ADVANCED (every setting)", "РАСШИРЕННОЕ (все настройки)" }, { "SIMPLE (the main settings; K/L: advanced)", "ПРОСТОЕ (главное; K/L: расширенное)" },
    { "Classic (calm)", "Classic (спокойный)" }, { "Dynamic", "Dynamic (живой)" }, { "RealDrone (a pilot flies it)", "RealDrone (ведёт пилот)" },
    { "half (edges kept)", "половина (края сохранены)" }, { "full", "полное" }, { "ON (only past ours)", "ВКЛ (только за нашими)" },
    { "the game's (a loop)", "игры (по кругу)" }, { "ours (by the clock)", "наш (по часам)" },
    { "OFF (not drawn: faster)", "ВЫКЛ (не рисуется: быстрее)" }, { "ON (stored by the sky's level now)", "ВКЛ (по яркости неба)" },
    { "OFF (as seen)", "ВЫКЛ (как видно)" }, { "ours (by its height: orange low)", "наш (по высоте: низко оранжевый)" }, { "the game's", "игры" },
    { "the game's (weakened by the row below)", "игры (ослаблена строкой ниже)" }, { "ours", "наша" },
    { "our moon (the sun's arc, our shadows)", "наша луна (по дуге солнца, наши тени)" }, { "the game's moon (its shadows)", "луна игры (её тени)" },
    { "modern (GGX, PBR)", "современная (GGX, PBR)" }, { "the game's (Blinn-Phong)", "игры (Блинн-Фонг)" },
    { "all lights", "все источники" }, { "sun only", "только солнце" }, { "found only", "только найденные" }, { "map + found", "карта + найденные" },
    { "map only", "только карта" }, { "half of the screen", "половина экрана" }, { "the screen's", "как экран" },
    { "overcast photo", "пасмурное фото" }, { "clear and punchy", "чистый и сочный" }, { "warm film", "тёплая плёнка" }, { "photo (DLSS-like)", "фото (как DLSS)" }, { "DLSS 5 (uplift)", "как DLSS 5" },
    { "falls with the post", "падает со столбом" }, { "goes out", "гаснет" },
    { "the game's (default)", "игры (по умолчанию)" }, { "ours (our sky and clouds)", "наше (наше небо и облака)" },
    { "by hand (rain, clouds below)", "вручную (дождь, облака ниже)" }, { "clear", "ясно" }, { "fair (cumulus)", "малооблачно (кучевые)" },
    { "cloudy", "облачно" }, { "overcast", "пасмурно" }, { "storm", "гроза" }, { "cirrus", "перистые" },
    { "colour", "цвет" }, { "pearl", "перламутр" }, { "colour shift (chameleon)", "хамелеон" }, { "candy", "кэнди" }, { "chrome", "хром" },
    { "satin (semi-gloss)", "сатин (полуглянец)" }, { "matte", "матовый" }, { "matte metallic (frozen)", "матовый металлик" },
    { "English", "English" }, { "Russian", "Русский" },
    // the simple view's names
    { "Menu", "Меню" }, { "Quality", "Качество" }, { "Clock shift, h", "Сдвиг часов, ч" }, { "Sunrise at", "Восход в" }, { "Sunset at", "Закат в" },
    { "Sky (a preset)", "Небо (пресет)" }, { "Cloud cover", "Облачность" }, { "Cloud quality (costs)", "Качество облаков (дорого)" },
    { "Weather now", "Погода сейчас" }, { "Changes by itself", "Меняется сама" }, { "A change takes, minutes", "Смена длится, мин" },
    { "Shadow quality (costs)", "Качество теней (дорого)" }, { "Shadow reach, m (costs)", "Дальность теней, м (дорого)" },
    { "Shadow softness (sun size)", "Мягкость теней (размер солнца)" }, { "Ambient occlusion", "Затенение (AO)" },
    { "Sky occlusion (costs)", "Затенение неба (дорого)" }, { "Bounce light (costs)", "Отражённый свет (дорого)" }, { "Haze", "Дымка" },
    { "Light shafts (costs)", "Лучи света (дорого)" }, { "Reflections", "Отражения" }, { "Reflection resolution, % (costs)", "Разрешение отражений, % (дорого)" },
    { "Sharp detail at full size", "Резкие детали в полном размере" }, { "Wet ground", "Мокрая земля" }, { "Small puddles (mirrors)", "Маленькие лужи (зеркала)" },
    { "Big puddles (matte)", "Большие лужи (матовые)" }, { "Parallax on roads (costs)", "Параллакс на дорогах (дорого)" }, { "Relief (costs)", "Рельеф (дорого)" },
    { "Lighting model", "Модель освещения" }, { "Lamp brightness", "Яркость фонарей" }, { "Lamp shadows on walls (costs)", "Тени фонарей на стенах (дорого)" },
    { "Lamp light at half resolution", "Свет фонарей в половинном разрешении" }, { "Headlight beams in the air", "Лучи фар в воздухе" },
    { "Traffic cars' lights", "Фары трафика" }, { "Falling rain", "Падающий дождь" }, { "Drops on the lens", "Капли на объективе" },
    { "Drops on the car", "Капли на машине" }, { "Wind, m/s", "Ветер, м/с" }, { "Leaves sway (costs)", "Качание листвы (дорого)" },
    { "Look (a preset)", "Вид (пресет)" }, { "Exposure, EV", "Экспозиция, EV" }, { "Contrast", "Контраст" },
    // the menu's own words
    { "the whole section", "весь раздел" }, { "view: ", "вид: " }, { "  (U: list)", "  (U: список)" }, { " new since 1.98    ", " новое с 1.98    " },
    { " experimental", " экспериментальное" }, { "   (the section is off)", "   (раздел выключен)" }, { "default", "по умолчанию" },
    { "range", "диапазон" }, { "step", "шаг" }, { "now", "сейчас" }, { "more above", "ещё выше" }, { "more below", "ещё ниже" },
    { "keys: I/O select   K/L change   Shift+I/O next section   J default   H save   P hide menu   Y the mod on / off",
      "клавиши: I/O выбор   K/L изменить   Shift+I/O след. раздел   J по умолчанию   H сохранить   P скрыть меню   Y мод вкл / выкл" },
    { "      Ctrl+B benchmark: what costs how much here, day and night (2-3 min; park the car, hands off; B stops)",
      "      Ctrl+B замер: что сколько стоит здесь, днём и ночью (2-3 мин; поставьте машину, не трогайте; B стоп)" },
    { "keys: I/O select   Shift+I/O section   K/L change   J default   H save all   P hide   Shift+P reload   Shift+U capture   U views",
      "клавиши: I/O выбор   Shift+I/O раздел   K/L изменить   J по умолчанию   H сохранить   P скрыть   Shift+P перезагрузка   Shift+U снимок   U виды" },
    { "bench: Ctrl+B quick (sections, 2-3 min)   Ctrl+Shift+B passes (3 min)   Shift+B the selected setting   B stops",
      "замер: Ctrl+B быстрый (разделы, 2-3 мин)   Ctrl+Shift+B проходы (3 мин)   Shift+B выбранная настройка   B стоп" },
    // 2.2.0-dev.304: the tabs
    { "Settings", "Настройки" }, { "Lamps", "Лампы" }, { "DroneCam", "DroneCam" }, { "Views", "Виды" },
    { "     U: next tab", "     U: след. вкладка" }, { "QUALITY & MENU", "КАЧЕСТВО И МЕНЮ" },
    { "LAMP GROUPS WITHIN 60 M: ", "ГРУППЫ ЛАМП В 60 М: " }, { "custom", "свои" }, { "no map lamps here", "ламп карты рядом нет" },
    { "(the camera not known yet)", "(камера ещё не известна)" },
    { "VIEWS   [I/O] choose (shown at once)   [U] next tab", "ВИДЫ   [I/O] выбор (сразу)   [U] след. вкладка" },
    { "    L opens it, K closes it, J either way", "    L раскрыть, K свернуть, J переключить" },
    { "keys: I/O choose a view   U next tab   P hide", "клавиши: I/O выбор вида   U след. вкладка   P скрыть" },
    { "keys: I/O value   K/L change   handles: hold LMB, move the mouse   U next tab", "клавиши: I/O пункт   K/L изменить   ручки: держать ЛКМ и вести мышь   U след. вкладка" },
    { "keys: I/O select   K/L change (a heading: open / close)   Shift+I/O section   J default   H save   U next tab   P hide",
      "клавиши: I/O выбор   K/L изменить (заголовок: раскрыть / свернуть)   Shift+I/O раздел   J по умолч.   H сохранить   U вкладка   P скрыть" },
    { "      Y the mod on / off   Shift+P reload   Shift+U capture", "      Y мод вкл / выкл   Shift+P перезагрузка   Shift+U снимок" },
    { "[ ON ]", "[ ВКЛ ]" }, { "[ OFF - the game's own picture ]", "[ ВЫКЛ - картинка игры ]" }, { "[ ON - every section off: no cost ]", "[ ВКЛ - все секции выкл: мод не тратит ]" },
    { "    kept: %llu cells in %u blocks, scan.bin %.1f MB; %llu points seen; %d cells waiting (saved every 30 s)",
      "    записано: %llu ячеек в %u блоках, scan.bin %.1f МБ; точек: %llu; ждут записи: %d ячеек (раз в 30 с)" },
    { "    scan.bin: %.1f MB (NewLookBake.exe reads it; delete it to start over)",
      "    scan.bin: %.1f МБ (его читает NewLookBake.exe; удалите, чтобы начать заново)" },
    { "OFF (every lamp live)", "ВЫКЛ (все лампы живые)" }, { "ON + where: green baked, red live", "ВКЛ + где: зелёное запечено, красное живое" },
    { "    off in the lamp editor (every lamp live there)", "    выключено в редакторе ламп (там все лампы живые)" },
    { "    NewLookBake.exe makes NewLook_bake\\light.nlb (area_light.nlb: a test square)",
      "    NewLookBake.exe делает NewLook_bake\\light.nlb (area_light.nlb — тестовый участок)" },
    { "reading...", "чтение..." },
    { "    on: yellow a penumbra pixel, red its tile, green a tile without (the shares in NewLook.log)",
      "    вкл: жёлтое — пиксель полутени, красное — его плитка, зелёное — плитка без неё (доли в NewLook.log)" },
    { "    tiles with lamps: %d, with a penumbra: %d (%d%%); penumbra pixels %.1f%%",
      "    плиток с лампами: %d, с полутенью: %d (%d%%); пикселей полутени %.1f%%" },
    { "    screen rays (of the pixels with lamps): car %.1f%%, long %.1f%%",
      "    экранные лучи (от пикселей с лампами): машины %.1f%%, длинные %.1f%%" },
    { "penumbra tiles", "плитки полутени" }, { "OFF (full size)", "ВЫКЛ (полный размер)" }, { "ON, glossy sharp", "ВКЛ, глянец резкий" }, { "ON everywhere", "ВКЛ везде" }, { "screen rays: red long, yellow car", "экранные лучи: красное длинные, жёлтое машины" },
    { "    round the camera: %d cells in %d tiles (to %.0f m), %d%% of the table%s",
      "    вокруг камеры: %d ячеек в %d плитках (до %.0f м), %d%% таблицы%s" },
    { "    map lamps baked: %d; changed since the bake: %d (live round them: bake again)",
      "    запечено ламп карты: %d; изменено после запекания: %d (вокруг них живой свет: запеките заново)" },
    // 2.2.0-dev.464: CARS, the regrouped menu
    { "CARS (paint, tyres)", "МАШИНЫ (краска, шины)" },
    { "the player's car: the paint finish (chameleon, chrome, matte...), clear coat and flakes, the sky and city in the paint, tyres; off: the game's paint",
      "машина игрока: покрытие (хамелеон, хром, матовое...), лак и частицы, небо и город в краске, шины; выкл: краска игры" },
    { "Paint finish", "Покрытие краски" }, { "New paint model", "Новая модель краски" }, { "Paint reflections", "Отражения на краске" },
    { "far mountains", "дальние горы" },
    { "clouds", "облака" },
    { "the night sky", "ночное небо" },
    { "the game's clouds", "облака игры" },
    { "haze", "дымка" },
    { "the sun and shafts", "солнце и лучи" },
    { "screen reflections", "экранные отражения" },
    { "the game's reflections", "отражения игры" },
    { "water", "вода" },
    { "wet ground", "мокрая земля" },
    { "puddles: where", "лужи: где" },
    { "spray from the wheels", "брызги из-под колёс" },
    { "grass", "трава" },
    { "glow", "свечение" },
    { "where they shine", "где горят" },
    { "the game's lamps and effects", "фонари и эффекты игры" },
    { "on the car: drops", "на машине: капли" },
    { "on the car: running drops", "на машине: стекание" },
    { "on the car: rivulets", "на машине: ручейки" },
    { "on the car: glints", "на машине: блики" },
    { "on the car: drying, glass", "на машине: высыхание, стёкла" },
    { "wind", "ветер" },
    { "spring", "весна" },
    { "autumn", "осень" },
    { "winter", "зима" },
    { "star filter", "звёздный фильтр" },
    { "lens smear", "смаз линзы" }, { "motion blur", "размытие в движении" },   // (2.2.0-dev.529)
    { "headlight ray bursts", "лучи от фар" },
    { "special modes", "особые режимы" },
    { "finish", "покрытие" },
    { "paint", "краска" },
    { "reflections on the car", "отражения на машине" },
    { "light and shade on the car", "свет и тени на машине" },
    { "tyres", "шины" },
    { "crash replay (Crash: 2)", "повтор аварии (Авария: 2)" }, { "billboard jump", "прыжок через плакат" },   // 2.2.0-dev.517
    { "race finish scene", "сцена финиша гонки" }, { "near miss", "почти задел" },   // 2.2.0-dev.519
    // 2.2.0-dev.462: the choices that had no Russian
    { "everything", "всё" }, { "the grass", "трава" }, { "day and night", "день и ночь" }, { "day only", "только день" }, { "night only", "только ночь" },
    { "25% of the screen", "25% экрана" }, { "50% of the screen", "50% экрана" }, { "80% of the screen", "80% экрана" }, { "100% (full)", "100% (полное)" },
    { "2048 x 4 (64 MB)", "2048 x 4 (64 МБ)" }, { "3072 x 4 (144 MB)", "3072 x 4 (144 МБ)" }, { "4096 x 4 (256 MB)", "4096 x 4 (256 МБ)" },
    { "OFF (all maps, as usual)", "ВЫКЛ (все карты, как обычно)" }, { "only map 1 (red, near)", "только карта 1 (красная, ближняя)" },
    { "only map 2 (green)", "только карта 2 (зелёная)" }, { "only map 3 (blue)", "только карта 3 (синяя)" }, { "only map 4 (yellow, far)", "только карта 4 (жёлтая, дальняя)" },
    { "off", "выкл" }, { "on", "вкл" }, { "all", "все" }, { "none", "нет" },
    { "auto (seen sky, the probe where unseen)", "авто (видимое небо, зонд вне экрана)" }, { "seen sky only (its mean where unseen)", "только видимое небо (среднее вне экрана)" },
    { "probe only (matched)", "только зонд (подогнан)" }, { "probe only, as drawn (no matching)", "только зонд, как нарисован (без подгонки)" },
    { "none (raw: the noise as it is)", "нет (шум как есть)" }, { "by gloss (puddles sharp)", "по глянцу (лужи резкие)" }, { "always 3x3 (soft)", "всегда 3x3 (мягко)" },
    { "1 GlossFix", "1 поправка глянца" }, { "2 wet darkening", "2 потемнение мокрого" }, { "4 wet reflection", "4 мокрое отражение" }, { "8 streaks", "8 полосы от огней" },
    { "16 shared wetness", "16 общая влажность" }, { "32 rain map", "32 карта дождя" }, { "64 ground map", "64 карта земли" }, { "128 bad numbers", "128 плохие числа" },
    { "256 reflection apply", "256 наложение отражений" }, { "512 wetness 0", "512 влажность 0" }, { "1024 lone-pixel cut", "1024 срез одиночных пикселей" }, { "2048 haze fade", "2048 угасание дымки" },
    { "a quarter (fastest)", "четверть (быстрее всего)" },
    { "the game's light (its own clock)", "свету игры (её часы)" }, { "our sun's height (the row below)", "высоте нашего солнца (строка ниже)" },
    { "breakable lamps (Ctrl+B)", "бьющиеся фонари (Ctrl+B)" }, { "+ all at game's road lamps", "+ все у дорожных фонарей игры" },
    { "off (all)", "выкл (все)" }, { "off at our lamps", "выкл у наших фонарей" },
    { "new: map + detail", "новый: карта + детали" }, { "old: screen ray", "старый: луч по экрану" },
    { "OFF (the widest cascade)", "ВЫКЛ (самый широкий каскад)" }, { "ON (all cascades)", "ВКЛ (все каскады)" }, { "TEST: nearer cascades only", "ТЕСТ: только ближние каскады" },
    { "ON (at night)", "ВКЛ (ночью)" }, { "ALWAYS ON (by day too: tunnels)", "ВСЕГДА (и днём: тоннели)" },
    { "0: never cut", "0: не отключать" }, { "1: cut last", "1: последними" }, { "2: normal", "2: обычно" }, { "5: cut first", "5: первыми" },
    { "ON (127.0.0.1:27060)", "ВКЛ (127.0.0.1:27060)" }, { "without all (list, cut, far, hid)", "без «все» (список, срез, даль, скрыт.)" },
    { "white hot", "горячее белое" }, { "black hot", "горячее чёрное" }, { "ironbow", "железная радуга" }, { "rainbow", "радуга" },
    { "by hand (rain, clouds below)", "вручную (дождь, облака ниже)" }, { "by the clouds (cloudiness)", "по облакам (облачность)" }, { "OFF (real minutes)", "ВЫКЛ (настоящие минуты)" },
    { "ON (needs SHADOWS > our shadow maps)", "ВКЛ (нужны ТЕНИ > наши карты теней)" }, { "ours: needs SHADOWS > our shadow maps ON", "наш: нужны ТЕНИ > наши карты теней ВКЛ" },
    { "as the game", "как в игре" }, { "not on the ground", "не на земле" }, { "all full", "все полные" }, { "off (every frame)", "выкл (каждый кадр)" },
    { "all magenta (1)", "всё пурпурное (1)" }, { "albedo magenta", "альбедо пурпурное" }, { "additive G3 magenta", "добавочный G3 пурпурный" }, { "no additive G3", "без добавочного G3" },
    { "normal straight up", "нормаль строго вверх" }, { "both alphas 1", "обе альфы 1" }, { "albedo alpha 1", "альфа альбедо 1" }, { "G3 alpha 1", "альфа G3 1" },
    { "matte, no specular", "матово, без бликов" }, { "picture before the game's sun", "картинка до солнца игры" }, { "picture after the game's sun", "картинка после солнца игры" },
    { "picture after our sun pass", "картинка после нашего прохода солнца" }, { "albedo right after the blades", "альбедо сразу после травинок" },
    { "albedo at the game's sun", "альбедо на солнце игры" }, { "depth at the game's sun (green ok, red wrong)", "глубина на солнце игры (зелёное верно, красное нет)" },
    { "why blades drop (colours)", "почему травинки пропадают (цвета)" },
    { "found only", "только найденные" }, { "map + found", "карта + найденные" }, { "map only", "только карта" },
};
static const int kUiN = sizeof(kUi) / sizeof(kUi[0]);

static bool Ru() { return g_p[P_LANG].v > 0.5f; }
// a menu word in the language (by its English text); not found: the English
static const char* L(const char* en)
{
    if (!en || !Ru()) return en;
    for (int i = 0; i < kUiN; ++i) if (!strcmp(kUi[i].en, en)) return kUi[i].ru;
    return en;
}
static const LangRow* LangOf(int idx)
{
    static int cache[1024];   // (0: not looked up; -1: none; else row + 1)   // (2.2.0-dev.304: was 512: settings 512+ had no Russian)
    if (idx < 0 || idx >= 1024) return 0;
    if (!cache[idx]) {
        cache[idx] = -1;
        for (int i = 0; i < kLangN; ++i) if (!strcmp(kLang[i].key, g_p[idx].key)) { cache[idx] = i + 1; break; }
    }
    return cache[idx] > 0 ? &kLang[cache[idx] - 1] : 0;
}
// a setting's label in the language (adv: its own label; simple: the simple view's name)
static const char* LabelOf(int idx, const char* en)
{
    if (!Ru()) return en;
    if (en != g_p[idx].label) { const char* r = L(en); if (r != en) return r; }
    const LangRow* r = LangOf(idx);
    return r && r->ru && r->ru[0] ? r->ru : en;
}
static const char* HelpOf(int idx)
{
    const LangRow* r = LangOf(idx);
    if (!r) return 0;
    const char* h = Ru() ? r->ruHelp : r->help;
    return h && h[0] ? h : 0;
}

// UTF-8: the number of characters (for padding to columns)
static int U8Len(const char* s) { int n = 0; for (; *s; ++s) if (((unsigned char)*s & 0xC0) != 0x80) ++n; return n; }
// s padded with spaces to w characters (cut if longer); a few rotating buffers
static const char* Pad(const char* s, int w)
{
    static char buf[8][256];
    static int k;
    char* b = buf[k++ & 7];
    int n = 0, i = 0;
    for (; s[i] && i < 240; ++i) {
        if (((unsigned char)s[i] & 0xC0) != 0x80) { if (n == w) break; ++n; }
        b[i] = s[i];
    }
    while (n < w && i < 250) { b[i++] = ' '; ++n; }
    b[i] = 0;
    return b;
}
