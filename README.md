# AI Builder

A Geometry Dash editor mod that turns a text description into editor objects using the Anthropic Messages API.

## Target versions

- Geometry Dash: **2.2081**
- Geode SDK: **5.11.2**
- Platforms configured in CI: Windows, Android 32-bit, Android 64-bit

## Build

GitHub Actions builds the mod when you push a commit or manually start the **Build AI Builder** workflow from the Actions tab. Download the matching artifact from a successful run.

For a local build, install the Geode CLI and the matching Geode SDK, then run:

```sh
geode build
```

For Android, install the Android SDK binaries for your device architecture and use `geode build -p android32` or `geode build -p android64`.

## Setup in Geometry Dash

1. Install the generated `.geode` package into your Geode mods folder.
2. Open the AI Builder mod settings.
3. Enter your own Anthropic API key there. Do not post it in issues, screenshots, source files, or chat.
4. Open the Geometry Dash level editor, tap **AI**, describe a small section, and press **Build**.

## Important notes

- The API key is not included in this repository. It is entered locally in the mod settings.
- API usage may incur charges under the account associated with the key. Check the provider's pricing and usage controls before use.
- Generated object IDs are checked against the local game's object toolbox, but the model can still choose unsuitable placements.
- The current implementation is an initial source baseline. A successful GitHub Actions build and in-game testing are required before calling it verified.