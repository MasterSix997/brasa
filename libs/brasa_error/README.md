# Brasa Error

Error handling for C++20 in three layers, each built on the previous one, allowing you to stop at any layer.

| Layer                                | Header                        | Build feature | Purpose                                                                                             |
|--------------------------------------|-------------------------------|---------------|-----------------------------------------------------------------------------------------------------------|
| [1. Results](#1-results)             | `brasa_error/brasa_error.hpp` | always built  | Failures returned as values for the caller to handle.                                          |
| [2. Faults](#2-faults)               | `brasa_error/fault.hpp`       | `error_fault` | Bugs and broken assumptions that leave the normal execution flow and are contained by an execution unit. |
| [3. Crash handler](#3-crash-handler) | `brasa_error/crash.hpp`       | `error_crash` | One callback at the process boundary for intercepted crashes.                                   |

## Contents

- [1. Results](#1-results)
- [2. Faults](#2-faults)
- [3. Crash handler](#3-crash-handler)
- [C API](#c-api)
- [Cost](#cost)

## 1. Results

```cpp
#include <brasa_error/brasa_error.hpp>

namespace err = brasa::err;
```

### 1.1 Declaring errors

Each error domain is declared as an `enum class` with an unsigned underlying type of up to 32 bits, such as `std::uint32_t`. Its members represent the possible failures in that area.

```cpp
// One enum class per part of the game, listing how that part can fail.
// The library calls such an enum an error domain.
enum class FileError : std::uint8_t {
    OpenFailed,
    ReadFailed,
    WriteFailed,
    CloseFailed
};

enum class ConfigError : std::uint8_t {
    MissingKey,
    InvalidValue,
    ValueOutOfRange,
    DuplicateKey
};

enum class LevelError : std::uint8_t {
    LoadFailed,
    InvalidFormat,
    UnsupportedVersion,
    InvalidEnemyCount,
    TooManyEnemies
};
```

### 1.2 Returning a value or a failure

A function that can fail returns a `Result`: either the value it promises or an error from the declared domain.

```cpp
// Returns the file's text, or a FileError.
err::Result<std::string, FileError> read_file(const std::string& path) {
    std::ifstream file(path);

    if (file) {
        std::stringstream text;
        text << file.rdbuf();
        return text.str(); // returning a value makes the Result a success
    } else {
        return err::fail(FileError::OpenFailed); // fail creates an Error. Returning it makes the Result a failure
    }
}
```

The caller checks which result it received:

```cpp
auto settings = read_file("settings.cfg");
if (settings)
    std::cout << settings.value(); // value() is the std::string
else
    std::cerr << "could not read: " << settings.error().code_name() << '\n'; // prints "OpenFailed"
```

- A `Result` is always exactly one of the two. Testing it (`if (settings)` or `has_value()`) says which.
- `value()` and `error()` abort the process if asked for the side that is not there. After a test, `assume_value()` and `assume_error()` skip that check.
- A `Result` is move-only, and operations that consume it, seen below, are called on `std::move(result)`.

### 1.3 Operations without a value

A function that returns no value but can succeed or fail returns a `Status` and signals success with `ok()`.

```cpp
// Writes the text, or fails with a FileError.
err::Status<FileError> write_file(const std::string& path, const std::string& text) {
    std::ofstream file(path);
    if (!file)
        return err::fail(FileError::OpenFailed);
    if (!(file << text))
        return err::fail(FileError::WriteFailed);

    file.close();
    if (!file)
        return err::fail(FileError::CloseFailed);

    return err::ok(); // success, with nothing to return
}
```

### 1.4 Describing the failure

The code says what failed. A message and named fields say the rest, and they can be added where the error is created.
> This is `read_file` again, with a richer failure:

```cpp
if (file) {
    /* ... */
} else {
    return err::fail(FileError::OpenFailed, "cannot open '{}'", path) // a std::format message, checked at compile time
        .with("path", path); // a named field
}
```

You can also use `.with(ERR_FIELD(path))`. `ERR_FIELD(expr)` names a field after the expression itself.

Printing an error shows all of it, plus where it was created:

```cpp
if (!settings)
    std::cerr << std::format("{}", settings.error());
```

```
FileError::OpenFailed: cannot open 'settings.cfg'
  path: settings.cfg
  at read_file (game.cpp:21)
```

### 1.5 Passing failures up

When an operation depends on others that can fail, checking each result manually can make the flow repetitive. For example, backing up the settings with nested checks:

```cpp
err::Status<FileError> back_up_settings() {
    auto settings = read_file("settings.cfg");
    if (settings) {
        auto written = write_file("settings.bak", settings.value());
        if (written) {
            return err::ok();
        } else {
            return std::move(written).error();
        }
    } else {
        return std::move(settings).error();
    }
}
```

This works, but repeats error propagation at each step and adds nesting as more operations are added. The macros below perform the check and return early on failure:

- `ERR_TRY(declaration, expression)` declares a variable with the value on success; on failure, it returns the original error.
- `ERR_TRY_MAP(declaration, code, expression)` declares a variable with the value on success; on failure, it returns a new error with the specified code and keeps the original error as its cause.
- `ERR_CHECK(expression)` continues on success; on failure, it returns the original error.
- `ERR_CHECK_MAP(code, expression)` continues on success; on failure, it returns a new error with the specified code and keeps the original error as its cause.

`ERR_CHECK` and `ERR_CHECK_MAP` accept both `Status` and `Result`. Any success value is discarded.

The same backup using macros:

```cpp
err::Status<FileError> back_up_settings() {
    ERR_TRY(std::string text, read_file("settings.cfg"));
    ERR_CHECK(write_file("settings.bak", text));
    return err::ok();
}
```

When the steps can fail in different domains, `Group` combines the domains the function can return.

```cpp
// `load_config` can fail when reading the file or looking up a key:

struct Config {
    int volume = 50;
};

using ConfigErrors = err::Group<FileError, ConfigError>;

err::Result<Config, ConfigErrors> load_config(const std::string& path) {
    // ERR_TRY: on success, declares text with the value; on failure, returns the FileError from read_file.
    ERR_TRY(std::string text, read_file(path));

    const std::optional<int> volume = find_number(text, "volume");
    if (!volume)
        return err::fail(ConfigError::MissingKey).with("key", "volume");

    return Config{.volume = *volume};
}
```

```cpp
// `load_level` presents file failures as a failure to load the level.
// The original error remains available as the cause.

struct Level {
    std::string name;
    int enemies = 0;
};

err::Result<Level, LevelError> load_level(const std::string& name) {
    // ERR_TRY_MAP: on failure, returns LevelError::LoadFailed, caused by the FileError.
    ERR_TRY_MAP(std::string text, LevelError::LoadFailed, read_file("levels/" + name + ".lvl"));

    Level level{.name = name, .enemies = find_number(text, "enemies").value_or(0)};
    if (level.enemies < 0)
        return err::fail(LevelError::InvalidEnemyCount).with(ERR_FIELD(level.enemies));
    if (level.enemies > 500)
        return err::fail(LevelError::TooManyEnemies).with(ERR_FIELD(level.enemies));

    return level;
}
```


```cpp
// Groups nest. `start_game` allows the error domains of all its steps:

using GameErrors = err::Group<ConfigErrors, LevelError>;

err::Status<GameErrors> start_game() {
    ERR_TRY(Config config, load_config("settings.cfg")); // the ConfigErrors fit in GameErrors
    ERR_TRY(Level level, load_level("forest"));
    ERR_CHECK(write_file("last_level.txt", level.name)); // ERR_CHECK: for a Status, continue or return the failure
    play(config, level); // play: your code
    return err::ok();
}
```

- A failure moves up only into a `Result` whose specification allows its domain, which the compiler checks. It is never narrowed silently.
- Each expression is evaluated once. `ERR_TRY` and `ERR_TRY_MAP` declare a variable, so they need braces when used as the body of an `if`.

### 1.6 Falling back

Not every failure needs to go up. These take a `Result` by move and give a plain value:

```cpp
// The volume from the settings, or 50 if they could not be loaded. Nothing is reported.
int volume = load_config("settings.cfg")
    .transform([](const Config& config) { return config.volume; }) // map the value, keep the failure
    .unwrap_or(50);

// Settings ship with the game, so their absence is a bug, not a situation to handle.
Config config = load_config("settings.cfg").expect("settings.cfg ships with the game");
```

- `unwrap_or(value)` gives a fallback. `unwrap_or_else(function)` computes it from the error, only on failure.
- `unwrap()` and `expect(note)` treat a failure as a bug. With the fault layer they raise a fault, covered in [section 2](#22-raising-faults). Without it they print the error and abort.
- `and_then(next)` chains another step that can fail. `or_else(recover)` tries to recover. `transform_error(map)` maps the error.
- `ignore()` drops a result on purpose.

### 1.7 Reading a failure

```cpp
// Use `view()` to inspect an error and access its details.

auto started = start_game();
if (!started) {
    const err::ErrorView error = started.error().view();
    if (error.as<LevelError>() == LevelError::LoadFailed)
        std::cerr << "the level could not be loaded\n";

    for (auto cause = error.cause(); cause; cause = cause->cause())
        std::cerr << cause->domain_name() << "::" << cause->code_name() << '\n'; // "FileError::OpenFailed"
}
```

To print the full description of the failure and its cause chain:

```cpp
if (!started)
    std::cerr << std::format("{}", started.error());
```

```
LevelError::LoadFailed
  at load_level (game.cpp:47)
  caused by FileError::OpenFailed: cannot open 'levels/forest.lvl'
    path: levels/forest.lvl
    at read_file (game.cpp:21)
```

### 1.8 Customizing

**A field of your own type.** `.with` accepts text, `bool`, numbers and anything with a `std::formatter`. Anything else needs one specialization:

```cpp
struct SpawnPoint {
    int x = 0;
    int y = 0;
};

// Define a specialization to format SpawnPoint when used as a field value.
template<> struct brasa::err::FieldValue<SpawnPoint> {
    static std::string text(SpawnPoint point) {
        return "{x: " + std::to_string(point.x) + ", y: " + std::to_string(point.y) + "}";
     }
};

// In load_level: the field shows as "spawn: {x: 12, y: 40}".
return err::fail(LevelError::TooManyEnemies).with("spawn", SpawnPoint{12, 40});
```

**A domain's identity and cost.** Every member of `domain_traits` is optional:

```cpp
template<> struct brasa::err::domain_traits<FileError> {
    static constexpr std::string_view name = "File"; // printed as "File::OpenFailed"
    static constexpr std::string_view stable_key = "my_game.file_error"; // the domain ID survives renaming the enum
    static constexpr bool capture_origin_trace = false; // misses are frequent: skip stack capture in debug builds
};
```

Code names are reflected for values up to 128. A larger code needs a `static std::string_view code_name(FileError code)` member, or prints as `File::#200`.

## 2. Faults

A `Result` is for failures that are part of the job, like a missing file. A fault is for things that should never happen: a bug, a broken assumption. Instead of returning, a fault stops the code it happens in and is caught at a boundary you choose, so the rest of the program keeps running.

Containment requires exception support and a compatible unit. A fault terminates the process if either is missing, if it crosses a `noexcept` function, or if it is raised during unwinding.

Include `<brasa_error/fault.hpp>` to use this layer.

### 2.1 Stopping a bug

```cpp
// Fault: A bug in the caller of `spawn_enemies`, stopped before it takes the game down.

void spawn_enemies(Level& level, int count) {
    // A precondition: a negative count is a bug in whoever called this function.
    ERR_ASSERT_PRECONDITION(count >= 0, "count {}", count);
    level.enemies += count;
}

void setup_forest(Level& level) {
    // The game runs each level's setup inside an execution unit: the boundary that stops faults.
    auto outcome = err::execution_unit({.name = "SetupForest"}, [&] {
        spawn_enemies(level, -3); // the assert fails: the rest of this block is skipped
        start_music(level);
    });

    // the fault stopped here, and the game is still running
    if (outcome.faulted()) {
        level = load_level("menu").expect("the menu level ships with the game");
    }
}
```

The failed assert is reported, by default to stderr:

```
[fault] Precondition at spawn_enemies (game.cpp:63)
  AssertCode::Failed: count -3
    condition: count >= 0
  context: SetupForest
  resolution: required Unit, contained by SetupForest
```

- On the way out, destructors run as usual. Nothing else in the block does.
- The unit is not a transaction and restores nothing. Deciding what to do next, here loading the menu, is up to the code that opened it.
- `outcome.fault()` returns a pointer to the contained fault, or `nullptr` on success. The fault exposes its kind, error and raise location.
- Exceptions that are not faults pass through units untouched.

### 2.2 Raising faults

Asserts are the most common way to raise a fault. All of them stay active in release builds, except the debug one.

```cpp
ERR_ASSERT_PRECONDITION(count >= 0); // the caller broke this function's contract
ERR_ASSERT_POSTCONDITION(level.enemies <= 500); // this function broke its own contract
ERR_ASSERT_INVARIANT(std::ssize(enemies) == level.enemies); // a state that must never exist
ERR_ASSERT_INTEGRITY(heap_memory_intact()); // data the whole process relies on is corrupt
ERR_ASSERT_DEBUG(std::ranges::all_of(enemies, &Enemy::alive)); // too costly for release: not evaluated under NDEBUG
ERR_ASSERT_UNREACHABLE(); // takes no condition. It marks code that must never run, and ends a function without a return:

// All accept an optional message.
ERR_ASSERT_PRECONDITION(count >= 0, "count: `{}` is less than 0", count);
```

```cpp
int enemy_health(Difficulty difficulty) {
    switch (difficulty) {
        case Difficulty::Easy: return 50;
        case Difficulty::Hard: return 150;
        default: ERR_ASSERT_UNREACHABLE("unknown difficulty {}", static_cast<int>(difficulty));
    }
}
```

The condition is evaluated once, and the message arguments only when it is false.

Other ways to raise a fault, including from a `Result`:

```cpp
// A failure this code cannot handle, turned into a fault.
Config config = load_config("settings.cfg").expect("settings.cfg ships with the game");

// The same, with an error built on the spot.
err::raise(LevelError::TooManyEnemies, "{} enemies in '{}'", level.enemies, level.name);

// Something so wrong the process must end.
err::panic("required graphics backend is unavailable");
```

### 2.3 How far a fault goes

Units can be nested, and not every fault should stop at the nearest one. Each unit declares what it can contain, and each fault says how far it must go before something may contain it. There are three scopes:

- **Unit**: the fault concerns one piece of work. The innermost unit stops it.
- **Domain**: the fault means a whole subsystem is in a bad state. It passes units that only contain Unit faults and stops at the nearest unit with sufficient scope, such as `.contains = err::ContainmentScope::Domain`.
- **Process**: nothing may contain it. It is reported and the process aborts.

```cpp
// Forest owns the level from loading to the end of the game.
// SetupForest marks the preparation step. Its caller escalates a failure
// when it decides the whole level must be abandoned.

void play_forest(const Config& config, int enemy_count) {
    auto level_outcome = err::execution_unit({.name = "Forest", .contains = err::ContainmentScope::Domain}, [&] {
        Level level = load_level("forest").expect("the forest level ships with the game");
        auto setup_outcome = err::execution_unit({.name = "SetupForest"}, [&] {
            spawn_enemies(level, enemy_count); // Unit: a failed precondition stops at SetupForest
            ERR_ASSERT_INVARIANT(level.enemies <= 500); // Domain: passes SetupForest, stopped by Forest
        });

        if (err::Fault* fault = setup_outcome.fault())
            err::raise(std::move(*fault), err::ContainmentScope::Domain);

        start_music(level);
        play(config, level);
    });

    if (level_outcome.faulted()) {
        Level menu = load_level("menu").expect("the menu level ships with the game");
        play(config, menu);
    }
}
```

The precondition fault stops at `SetupForest`. The caller decides to abandon the level and raises the fault again with **Domain** scope. The invariant fault already requires that scope and goes straight to `Forest`.

In both cases, the level is destroyed and the game returns to the menu. Changes to shared state remain the game's responsibility.

### 2.4 Guard - Units that return a value

`guard` is a unit for a body that returns something. If it contains a fault, the returned `Result` has an error in the `FaultKind` domain, with the fault's error as its cause. Faults requiring a wider scope continue outward, just as with `execution_unit`.

```cpp
// The number of enemies spawned, or the fault as an error.
err::Result<int, err::FaultKind> spawned = err::guard({.name = "SpawnWave"}, [&] {
    spawn_enemies(level, 8);
    return 8;
});
```

### 2.5 Context

The names of the open units form a path that every report shows, such as `context: SetupForest` above. `ContextScope` adds a name without being a unit, until the end of its block. Neither allocates.

```cpp
auto outcome = err::execution_unit({.name = "SetupForest"}, [&] {
    err::ContextScope scope("SpawnEnemies"); // reports from here show "SetupForest > SpawnEnemies"
    spawn_enemies(level, 5);
});
```

### 2.6 Reports

Sometimes something is wrong but the code can go on. `report` tells someone and continues.

```cpp
err::Result<Config, ConfigErrors> load_config(const std::string& path) {
    ERR_TRY(std::string text, read_file(path));

    const std::optional<int> volume = find_number(text, "volume");
    if (!volume)
        err::report(ConfigError::MissingKey, "no volume in '{}', using 50", path); // written, then execution goes on

    return Config{.volume = volume.value_or(50)};
}
```

`report(error)` reports an existing error without consuming it.

### 2.7 Sinks

Sinks receive emitted reports and faults as `ReportEvent` objects. Without registered sinks, they go to stderr.

A sink can forward these events to an editor console:

```cpp
class EditorConsole final : public err::ReportSink {
public:
    // Called on the thread that reported. No library lock is held, so this may block or lock.
    void write(const err::ReportEvent& event) noexcept override {
        try {
            std::string line = err::describe(event);
            const std::lock_guard lock(m_mutex);
            m_lines.push_back(std::move(line));
        } catch (...) {
            // This console drops the event if formatting or storage fails.
        }
    }

private:
    std::mutex m_mutex;
    std::vector<std::string> m_lines;
};

// Registered for as long as this object lives.
err::SinkRegistration console_registration = err::add_report_sink(std::make_shared<EditorConsole>());
```

If `write()` calls `err::report()`, the resulting report goes directly to stderr, avoiding another call to the sinks on the same thread. The implementation of `write()` must not throw exceptions or raise faults.

### 2.8 Policies

The policy decides what to report, how far a fault must go and when to break into the debugger. By default, everything is reported. Faults keep their minimum scope and break into an attached debugger.

Uncontained faults are always reported before the process terminates.

Different parts of a program may want different decisions. A dedicated server, for example, would rather restart than keep running a level in an invalid state:

```cpp
class ServerPolicy final : public err::FaultPolicy {
public:
    err::Resolution resolve(const err::PolicyQuery& query) const noexcept override {
        err::Resolution resolution = err::default_resolution(query); // start from the default
        if (query.min_scope == err::ContainmentScope::Domain)
            resolution.required = err::ContainmentScope::Process; // a broken domain ends the process

        resolution.debug_break = false;
        return resolution;
    }
};

const ServerPolicy server_policy;
err::set_process_policy(&server_policy); // for the whole process
```

A unit can install its own policy for what runs inside it, such as the forest level running with the server's rules inside an editor:

```cpp
auto outcome = err::execution_unit({.name = "SetupForest", .policy = &server_policy}, [&] {
    spawn_enemies(level, 5); // decided by ServerPolicy, whatever the process policy is
});
```

The innermost unit with a policy decides. Otherwise, the process policy applies, falling back to the default if none is set. A policy can make a fault go further than its minimum scope, never less far.

## 3. Crash handler

One callback for uncontained faults, `std::terminate` and the fatal signals or exceptions intercepted on the platform. It is called at most once per process.

### 3.1 Installing

```cpp
#include <brasa_error/crash.hpp>

// Called at most once for an intercepted crash.
void on_crash(const err::crash::CrashReport& report) {
    write_crash_marker(report.description); // your code: next launch, offer to send a report
}

int main(int argc, char** argv) {
    err::crash::install({.on_crash = on_crash, .suppress_system_dialogs = true});

    // run_main: the root of the context, the process policy, and any exception that escapes becomes a fault.
    return err::run_main([&] { return run_game(argc, argv); }, &server_policy);
}
```

- `suppress_system_dialogs` keeps Windows from showing its own crash windows, so the process ends right after the callback.
- After the callback returns, the process dies as it would have without it, so system crash reports and debuggers keep working.
- A later `install` only replaces the callback. `uninstall()` restores what was there before.

### 3.2 What the callback gets

`restricted` indicates when the callback must avoid allocations and locks. Otherwise, `event` provides the full report:

```cpp
void on_crash(const err::crash::CrashReport& report) {
    if (report.restricted) {
        // A hard crash: an access violation, a fatal signal, abort(), a pure virtual call.
        // Memory may be corrupt: no allocation, no locks, only OS calls allowed.
        write_crash_marker(report.description); // e.g. "access violation"
    } else {
        // An orderly death: a fault nothing could contain, or std::terminate.
        // The event delivered to sinks is available here.
        save_report_file(err::describe(*report.event)); // `save_report_file` is your code
    }
}
```

`report.frames` holds the raw stack, and `report.unwinding_fault` the kind of a fault that was on its way when the crash happened, if any.

### 3.3 Other threads

`install` covers the thread that calls it. Each other thread creates a `ThreadGuard` first thing:

```cpp
void loader_thread() {
    const err::crash::ThreadGuard crash_guard; // full crash reports from this thread
    auto loaded = load_level("forest");
    if (!loaded)
        err::report(loaded.error());
    else
        use_loaded_level(std::move(loaded).value()); // your code
}
```

Without it, a crash on that thread is still caught, with less detail.

## C API

The C API lets you inspect errors and transfer them between modules without exposing C++ types to callers.

The `error_c_api` feature is off by default. Enabling it builds `brasa_error` as a shared library.

### 4.1 Receiving an error

Include `<brasa_error/c/error.h>`. A zero-initialized struct represents success. The caller owns any error it receives.

```c
brasa_error error = load_config("settings.cfg", &config);
if (brasa_error_failed(&error)) {
    char buffer[512];
    const size_t required = brasa_error_describe(&error, buffer, sizeof(buffer));
    const size_t written = required < sizeof(buffer) ? required : sizeof(buffer) - 1;
    fwrite(buffer, 1, written, stderr);
    brasa_error_reset(&error);
}
```

`load_config` is a function in your application. Here, it returns the error by value and writes to the output parameter `config` only on success.

`brasa_error_describe` writes a null-terminated description and returns its full length, excluding the terminator. Pass `NULL, 0` to find the required length before allocating a buffer.

`brasa_str` holds a pointer and a length. The bytes may include nulls and need no terminator.

- `brasa_error_reset` frees the payload and zeroes the error.
- `brasa_error_take` transfers ownership and zeroes the source.
- Messages, fields, frames and causes are borrowed. They become invalid when the owning error is moved or reset.
- A cause cannot be taken or reset separately.

### 4.2 Implementing the C++ side

Include `<brasa_error/c/bridge.hpp>` in the module that produces errors:

```cpp
extern "C" brasa_error write_config(const char* path, const char* text) noexcept {
    return brasa::err::c::from_status(write_file(path, text));
}
```

Declare the function in your application's C header and mark it with the module's export macro.

- `c::release` transfers ownership of an `Error`.
- `c::from_status` converts a `Status`.
- `c::from_result` moves the value into a callback, called only on success.
- `c::view` returns a borrowed `ErrorView`.

With `error_fault` enabled, `c::guard` turns a contained fault into a `FaultKind` error, keeping the original error as its cause.

Exceptions must not cross the C boundary. If an exception or fault escapes a `noexcept` function, the process terminates.

### 4.3 Identity and compatibility

Each domain exposed to C needs a `stable_key`, declared before the domain is first used.

Your library's C header declares:

- A constant for the domain ID.
- Matching error codes. Use `#define` with `UINT32_C` for values that exceed the `int` range allowed by C11 enums.

Check that the C and C++ values match:

```cpp
static_assert(err::c::exported_domain_id<FileError>() == GAME_FILE_ERROR_DOMAIN);
static_assert(static_cast<unsigned>(FileError::OpenFailed) == GAME_FILE_ERROR_OPEN_FAILED);
```

These names stand for the constants in your application's C header. C receives the error's concrete domain, even when the C++ result uses a `Group`.

Compare `brasa_error_c_abi_version()` with `BRASA_ERROR_C_ABI_VERSION` at startup. Modules that exchange errors must use the same shared library instance.

Reset errors before unloading any module that defines their payload, domain or source-location strings.

## Cost

- **Successful `Result`:** performs no allocations of its own. The returned object is larger than the value alone.
- **Errors:** messages, fields, causes and stack capture can allocate. Origin stack capture is enabled by default in debug builds.
- **Units and context:** maintain the thread's context stack without allocating on entry or exit.
- **Faults and reports:** the cost includes stack capture, formatting and sinks. Silencing a fault does not avoid constructing it.

**Known issue:** `ERR_ASSERT_INTEGRITY` still follows the normal path, with `restricted == false`. It must enter the restricted path before formatting, allocations or sink calls.
