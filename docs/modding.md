# Make a mod

A mod is a folder. It can change the game's rules, art, sounds and text, and you don't have to
build the game. Three small examples are in `data/mods`: copy the one closest to your idea.

| Example | Changes |
| --- | --- |
| `example_rules` | A vehicle's name, health and seats |
| `example_look` | The main menu picture and the button click |
| `example_text` | Messages of the game |

## Your first mod

1. Start the game, choose **Mods**, then **Open mods folder**. Mods in this folder survive an
   update of the game.
2. Copy `example_rules` there and rename the copy, such as `my_phoenix`.
3. Open its `modinfo.xml` in a text editor. Change `name`, `description` and `id`. The `id` must
   be yours alone, such as `org.example.my_phoenix`.
4. Open `rules/gamestate/vehicle_types.xml` and change the health.
5. Go back to the game, tick your mod and choose **OK**. Start a new campaign to see it.

A mod with a problem is orange in the list. Select it to read what is wrong.

## modinfo.xml

```xml
<?xml version="1.0"?>
<openapoc_modinfo>
	<name>Tougher Phoenix</name>
	<author>You</author>
	<version>1</version>
	<description>One or two sentences for the player.</description>
	<id>org.example.my_phoenix</id>
	<statepath>rules</statepath>  <!-- the folder with rules, if any -->
	<datapath>data</datapath>     <!-- the folder with art, sound and text, if any -->
	<requires><entry>org.openapoc.base</entry></requires>
	<conflicts><entry>org.example.other_phoenix</entry></conflicts>
</openapoc_modinfo>
```

`requires` and `conflicts` hold the ids of other mods. The game warns the player about them.

## Change rules

The rules of the game are in `data/mods/base/base_gamestate`. It is a zip file: unpack a copy to
look up names and values. Your mod repeats only what it changes, in a file of the same name.
`rules/gamestate.xml` must exist, even when it holds only `<gamestate/>`.

```xml
<vehicle_types>
	<entry>
		<key>VEHICLETYPE_PHOENIX_HOVERCAR</key>
		<value><health>140</health></value>
	</entry>
</vehicle_types>
```

- A new `key` makes a new object. Give it every value it needs, best by copying an existing one.
- `<entry op="delete"><key>…</key></entry>` removes an object.
- What you put in a list is added to it, so write only the new entries. The game repeats the old ones
  if you copy them too.
- `op="delete"` on the list itself, such as `<research op="delete">`, empties it first. Use this to
  change or remove an entry.

New rules apply to new campaigns. A saved game keeps the rules it began with.

## Change art, sound and text

Files under `datapath` replace the game's files with the same path. `data/ui/logo.png` in your mod
replaces `ui/logo.png`. **Use lower case in every file and folder name.** The game finds no others.

Much of the original art sits inside larger files. To replace one picture or sound, write an alias.
Put it in `aliases/` under your `datapath`, in a file that ends in `.alias`:

```xml
<openapoc>
	<alias type="image" id="xcom3/ufodata/titles.pcx">my_phoenix/menu.png</alias>
	<alias type="sample" id="RAWSOUND:xcom3/rawsound/strategc/intrface/button1.raw:22050">WAV:my_phoenix/click.wav</alias>
</openapoc>
```

The `id` is what the game asks for, letter for letter. You find it in the rules and in `data/forms`.
Pictures are PNG or PCX. A sound is `WAV:` and a file with one channel. Music is `ogg:` and an Ogg
Vorbis file, and `playlists/` says what plays where. The types are `image`, `imageset`, `sample`, `music`, `palette` and `voxelslice`.

- Names and descriptions of objects are in the rules.
- The text on screens and buttons is in `forms/`. Copy the `.form` file into your mod to change it.
- Other messages go in `text/strings.po`. `data/languages/openapoc.pot` lists most of them:

```po
msgid "OK"
msgstr "Aye!"
```

## Order

Mods load from top to bottom, and a later mod wins. Players change the order with **Load earlier**
and **Load later**.

## Share it

Zip the folder. Players unpack it into their mods folder, so that `modinfo.xml` is directly inside
`my_phoenix`. Never include files from the original game: X-COM: Apocalypse is not yours to share.
Name them by their path instead, and the game reads them from the player's own copy.

If something does not work, look in `log.txt`, in the same place as the mods folder.
