# Editor and DogWalk UI names use BEM

Element names and style names in editor Slint and DogWalk UI use BEM: `block__element--modifier`. DogWalk UI is the game shell, menus, HUD, and dialogs. Each block, element, and modifier is kebab-case: Latin letters, digits, and single dashes. `__` separates the block and the element. `--` attaches the modifier. The example is `hierarchy__row--selected`. A name states a role. `button--blue` names a color. A bare type name such as `label` names a widget. Neither is a name under this rule. Names are English.

Slint component types stay PascalCase (`HierarchyLineGutterCell`, `ShellButton`). BEM does not apply to those types.

EditorTheme tokens stay as they are (`app-bar`, `button-hover`). BEM does not apply to those tokens. Palette and radius stay [ADR 0039](0039-modern-dark-editor-theme.md).

The rule applies when an element name or a style name is added or changed. Current Slint files stay as they are until that edit. This decision does not rename them in bulk.

Player-only chrome outside DogWalk is out of scope. C# gameplay type names such as `LapFlow` and `PindaKid` are out of scope.

**Status:** accepted

Glossary: [docs/glossary.md](../glossary.md).

## Considered Options

- **Rename current Slint files to BEM in one pass** — rejected. New and edited names follow the rule. Untouched names stay.
- **BEM for EditorTheme tokens** — rejected. `app-bar` and `button-hover` stay tokens.
- **BEM or kebab-case for Slint component types** — rejected. Component types stay PascalCase.
- **Color names or bare widget types** (`button--blue`, `label`) — rejected. A name states a role.
- **The same rule for Player-only chrome outside DogWalk, and for C# gameplay types** — rejected. Scope is editor Slint and DogWalk UI.
- **Non-English element or style names** — rejected. Names are English.

## Consequences

An added or edited element name or style name in editor Slint or DogWalk UI is `block__element--modifier`, in English, and names a role. Slint component types and EditorTheme tokens are unchanged. Icon-versus-text on chrome actions stays [ADR 0042](0042-icon-first-chrome-labels.md). Terms: [docs/glossary.md](../glossary.md).
