# VIAM Multi-API Module Example
This example shows how to write a single modular resource which serves several APIs under one name, using `MultiResource` from Viam's C++ SDK.

This is a limited document. For a more in-depth understanding of modules, see the [documentation](https://docs.viam.com/registry/). For an introduction to modules which serve a single API, start with the [simple module example](https://github.com/viamrobotics/viam-cpp-sdk/tree/main/src/viam/examples/modules/simple).

## Purpose
Some hardware is naturally more than one kind of component. The resource in this example is a simulated motor with a built-in encoder: one object, configured once, which answers both motor and encoder requests and reports the same underlying position through each.

Without `MultiResource` this would take two resources with two names and some way of sharing state between them. With it, the machine config has a single entry, the constructor runs once, and clients reach the same resource through whichever API they ask for.

## Project structure
The `main.cpp` file defines the `EncodedMotor` resource and registers it.

`EncodedMotor` derives from `MultiResource<MotorPart, EncoderPart>`, which makes it both a `Motor` and an `Encoder`. A few points are specific to resources of this kind:

- A method which several APIs declare identically, such as `do_command`, is overridden once and serves all of them.
- `Motor` and `Encoder` both declare `get_properties(const ProtoStruct&)` with different return types, so one class cannot override both. Each is instead overridden in a small intermediate class (`MotorPart` and `EncoderPart`), and those intermediates are passed to `MultiResource` as the bases.
- The `ModelRegistration` is constructed without an API. The model is registered under the API of every base of the type which the constructor function returns, in this case motor and encoder.
- A model can only be registered once. To serve one model under several APIs, register a single `MultiResource` rather than one registration per API.

The `client.cpp` file connects to a machine running the module, gets the resource named `encoded1` once as a `Motor` and once as an `Encoder`, and checks that a move made through the motor API is visible through the encoder API and the reverse.

## Configuring and using the module
The `multi_module` binary generated after building is the entrypoint for this module. To connect this module with your machine, you must add this module's entrypoint to the machine's config. For example, this could be `/home/viam-cpp-sdk/build/install/bin/multi_module`. See the [documentation](https://docs.viam.com/registry/configure/#add-a-local-module) for more details.

Once the module has been added to your machine, add a component that uses the `viam:multi:encoded-motor` model. The component is configured once, under any one of the APIs it serves, and `viam-server` makes it available under all of them. This requires a version of `viam-server` with support for multi-API resources.

An example configuration could look like this:
```json
{
  "components": [
    {
      "name": "encoded1",
      "api": "rdk:component:motor",
      "model": "viam:multi:encoded-motor",
      "attributes": {
        "ticks_per_rotation": 100
      }
    }
  ],
  "modules": [
    {
      "type": "local",
      "name": "my-module",
      "executable_path": "/home/viam-cpp-sdk/build/install/bin/multi_module"
    }
  ]
}
```

The optional `ticks_per_rotation` attribute sets how many encoder ticks one motor revolution produces. It is checked in the `validate` method and handled in the constructor, defaulting to 1.0 if not present.

With the machine running this configuration and listening on `localhost:8080`, run `build/install/bin/multi_module_client 100`, passing the configured `ticks_per_rotation`. The script `etc/module_test/multi_entrypoint.sh`, run from the repository root, does all of this against a local `viam-server`, and also checks that removing the component removes it from both APIs.
