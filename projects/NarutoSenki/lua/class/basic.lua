--[[--
	Basic Types
]]

Team = {
    Akatsuki    = 'Akatsuki',
    Konoha      = 'Konoha'
}

local _None = 'None'

ns.CharactersLayout = {
    -- Page One
    -- {
        'Naruto',		'Sakura',		'Sai',			'Kakashi', --[[ Right ]] _None,	    _None,	 	    _None,
        'Shikamaru',	'Ino', 			'Choji',		'Asuma',   --[[ Right ]] 'Kiba', 	    'Hinata', 	    'Shino',
        'Neji', 		'Tenten', 		'Lee', 			_None,     --[[ Right ]] _None,         _None, 	        _None,
    -- },
    -- Page Two
    -- {
        _None, 		    'Tobirama',		'Hiruzen', 		'Minato',   --[[ Right ]] 'Jiraiya', 	'Tsunade', 		'Orochimaru',
        'Gaara',		_None,	 		'Kankuro',	 	'Chiyo',    --[[ Right ]] _None,        _None,          _None,
        'Sasuke', 		'Karin', 		'Suigetsu', 	'Jugo',     --[[ Right ]] _None,        _None,          _None,
    -- },
    -- Page Three
    -- {
        _None, 		   'Tobi', 		    'Konan',		_None,      --[[ Right ]] 'Pain',        _None,         _None,
        _None, 		    'Deidara', 		'Kakuzu', 		'Hidan',    --[[ Right ]] 'Kimimaro',    _None,         _None,
        'Itachi', 		'Kisame',		_None, 		    _None,      --[[ Right ]] 'Madara', 		 _None,         _None,
        -- },
    -- },
}

-- Name shown in the HUD for each character
ns.nameToCharacters = {
    ["Asuma"] = { "Asuma" },
    ["Chiyo"] = { "Chiyo" },
    ["Choji"] = { "Choji" },
    ["Deidara"] = { "Deidara" },
    ["Gaara"] = { "Gaara" },
    ["Hidan"] = { "Hidan" },
    ["Hinata"] = { "Hinata" },
    ["Hiruzen"] = { "Hiruzen" },
    ["Ino"] = { "Ino" },
    ["Itachi"] = { "Itachi" },
    ["Jiraiya"] = { "Jiraiya", "SageJiraiya" },
    ["Jugo"] = { "Jugo" },
    ["Kakashi"] = { "Kakashi" },
    ["Kakuzu"] = { "Kakuzu" },
    ["Kankuro"] = { "Kankuro" },
    ["Karin"] = { "Karin" },
    ["Kiba"] = { "Kiba" },
    ["Kimimaro"] = { "Kimimaro" },
    ["Kisame"] = { "Kisame" },
    ["Konan"] = { "Konan" },
    ["Rock Lee"] = { "Lee", "RockLee" },
    ["Minato"] = { "Minato" },
    ["Nagato"] = { "Nagato" },
    ["Naruto"] = { "Naruto", "NarutoSR", "SageNaruto", "RikudoNaruto" },
    ["Neji"] = { "Neji" },
    ["Orochimaru"] = { "Orochimaru" },
    ["Pain"] = { "Pain" },
    ["Sai"] = { "Sai" },
    ["Sakura"] = { "Sakura" },
    ["Sasuke"] = { "Sasuke", "ImmortalSasuke" },
    ["Shikamaru"] = { "Shikamaru" },
    ["Shino"] = { "Shino" },
    ["Suigetsu"] = { "Suigetsu" },
    ["Tenten"] = { "Tenten" },
    ["Tobi"] = { "Tobi", "Tobi2" },
    ['"Madara"'] = { "TobiB" },
    ["Tobirama"] = { "Tobirama" },
    ["Tsunade"] = { "Tsunade" },
}
