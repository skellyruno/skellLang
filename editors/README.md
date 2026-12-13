# SkellLang editor starter pack
SkellLang remains independent of any editor. These declarative definitions recognize plaintext .skell source and highlight a core vocabulary from the existing language examples. They do not open or decrypt .skellenc source, run programs, install services, or change compiler semantics.

## Notepad++
Download skelllang.udl.xml from the notepadpp directory. In Notepad++, select Language > User Defined Language > Define your language, then Import. Restart if necessary and open a .skell file. Select SkellLang in the Language menu if it isn't automatically selected. UDL is lexical and uses fixed keyword lists; optional dialect words can be highlighted outside their actual context. Cap/no cap are intentionally not reserved in the UDL because cap is a valid ordinary identifier. Notepad++ UDL cannot identify arbitrary function declarations as precisely as VS Code. Adjust Styles in the UDL dialog for other themes.

## VS Code
The vscode folder is a declarative local extension, not a published Marketplace extension. Copy that whole folder into your user extensions directory as skelly.skelllang-0.1.0 (on standard Windows installations, %USERPROFILE%\.vscode\extensions). Reload VS Code and open a .skell file. Choose SkellLang as the language mode if necessary. Your existing color theme works; choose Skelly Dark from Preferences: Color Theme only if desired. The TextMate grammar distinguishes core token categories and activates cap/no cap highlighting in the explicit Kult profile. It is an approximate syntax highlighter, not the compiler or a language server.

## Scope and validation
Starter coverage spans representative Rune, Codex, Talk, Signal and declarative plugin source. Structural XML/JSON and consistency tests are automated; visual import/inspection in Notepad++ and VS Code remains outstanding. No autocomplete, semantic diagnostics, debugger, marketplace distribution, or SkellForge integration yet. Source-of-truth compiler rules always override editor coloring.

## Signature palette
Skelly Dark uses Signal green `#49FF08` for keywords and the cursor, near-black `#080B09` for the background, bone-white `#F3F7F4` for ordinary text, red `#FF858D` for strings and errors, light blue `#86D9FF` for numbers and types, and purple `#C8A6FF` for functions and booleans. Both editor definitions share these tokens. Automated contrast checks require at least 4.5:1 against the editor background; physical editor import and visual inspection remain separate.
