# 🕸️ Material graphs

A material graph is a `.materialgraph` file that describes a material of 3D as typed nodes with stable ids, which tools and editors write instead of code. The command `haylen-shaderc` compiles it like a source of [the Haylen shader language](language.md): it writes the graph as a shader on the contract of its output, a surface, a toon or hair surface, an unlit surface, a particle, a sky, a volume of fog or a post material, and compiles that shader into a [Haylen shader package](format.md) with every variant of the contract. A renderer never compiles a graph, since the package holds the code of every target.

## A first graph

The file is one JSON object with the `parameters` of the material and the `nodes` of the graph, each node under its id:

```json
{
  "parameters": {
    "tint": {"type": "vec3", "color": true, "group": "Look"},
    "albedo": {"type": "texture"}
  },
  "nodes": {
    "color": {"type": "texture", "texture": "albedo"},
    "tinted": {"type": "multiply", "inputs": {"a": {"node": "color", "channels": "rgb"}, "b": {"parameter": "tint"}}},
    "out": {"type": "surface", "inputs": {"baseColor": {"node": "tinted"}, "roughness": 0.6}}
  }
}
```

```bash
haylen-shaderc tinted.materialgraph --include engine/shaders/include --output tinted.shader
```

The package takes the name of the file, `tinted`, and its programs are the variants of the program `surface3d` that the surface contract declares, as [variants](#variants) explains. Besides `parameters` and `nodes`, a graph holds the [`functions`](#functions) and the [`subgraphs`](#subgraphs) that its nodes call and the [`features`](#variants) that its material draws with.

## Variants

A graph of the output `surface`, `unlit`, `toon` or `hair` compiles the variants that the surface contract declares, without those of the attributes of the mesh that it never reads. A graph without the node `uv` or a node that takes its default from it leaves out `uv`, a graph without the node `vertexColor` leaves out `color`, and a graph without the nodes `normalMap` and `parallax`, whose code turns with the tangents of the mesh, leaves out `tangent`, which the output `hair` always reads. Those two nodes read the texture coordinates of the mesh too, whatever `uv` they take, since a mesh without tangents gives them its directions through its coordinates. A function that names an attribute in its code, such as `haylen_color`, keeps it. So a renderer draws a mesh that has an attribute the graph leaves out with the variant without it.

The key `features` names the features that the material draws with, as a list of names, such as `["shadows", "skinning"]`. The names belong to the renderer, and the command only keeps them in [the package](format.md#the-index), so the renderer can say which name a draw misses. What builds the graph reads the list and leaves out the variants of the other features with `--without`, as the build of an app of Haylen does.

## Parameters

A parameter is a value of the material that the app sets by its name, such as `material:set('tint', color)` in Haylen. Its `type` is `float`, `vec2`, `vec3`, `vec4` or `texture`. The numbers become members of the uniform block `graph_material` at the binding 6, in the order of their names, which both stages declare the same way and so share. The textures take the bindings 0 to 4 in the order of their names, each with a sampler of its name and `_sampler`, so a graph declares at most 5 textures. A post material keeps the bindings of its pass, so its block takes the binding 2 and its textures the bindings 5 to 9. A name is made of letters, digits and underscores, starts with a letter and does not start with `haylen_`, `graph_` or `gl_`.

The other keys describe the parameter for the tools of materials, as the tag [`@property`](language.md#properties) does:

| Key | Value | Meaning |
| --- | --- | --- |
| `color` | `true` or `false` | The `vec3` or `vec4` is a color. |
| `range` | `[minimum, maximum]` | The smallest and the largest value that an editor offers. |
| `unit` | text | The unit of the numbers, such as `m`. |
| `group` | text | The group that an editor shows the parameter in. |

## Nodes and links

A node is an object with its `type`, its `inputs` and, for a node that reads a texture, the `texture` parameter it reads. An input takes one of four values:

| Value | Meaning |
| --- | --- |
| A number | A constant, which fills an input of any size. |
| A list of 2 to 4 numbers | A constant vector. |
| `{"node": "id"}` | The value of the node of that id. A node with several outputs, such as `rayMarch`, needs the `output` it reads too, such as `{"node": "march", "output": "normal"}`. |
| `{"parameter": "name"}` | The value of a parameter that is a number or a vector. |

A link to a node or a parameter takes `channels` too, one to four of `xyzw` or of `rgba`, such as `{"node": "color", "channels": "rgb"}`, which picks those components of the value. A value is a `float`, a `vec2`, a `vec3` or a `vec4`. The inputs that a table marks as generic take the size of the widest of them, a `float` fills a generic input of any size, and two generic inputs of different vector sizes are an error. An input that a node leaves out takes its default, and a node without a default for an input that it leaves out is an error.

## Where a node runs

A node runs in one of four places, and each kind of node lists the places it can run in. A node that a place cannot run is an error that names the node and the place.

| Place | What runs there |
| --- | --- |
| Vertex | The `vertexOffset` of the output, once for each vertex. |
| Fragment | Every other field of an output of a mesh, once for each pixel. |
| Post | The `color` of a `post` output, once for each pixel of the image of the pass. |
| Field | The `distance` of a `rayMarch` and the `density` of a `fog`, many times for each pixel, at the points that the march visits. |

In a field, the `worldPosition` is the point that the march visits, so a field describes a shape or a volume around that point.

## The kinds of nodes

The values of the mesh and the scene, which take no inputs:

| Type | Value | Places |
| --- | --- | --- |
| `uv` | `vec2`, the first texture coordinates, or the coordinates on the image of the pass in a post material. | All |
| `worldPosition` | `vec3`, the position in the world in meters, or the point of the march in a field. | Vertex, fragment, field |
| `normal` | `vec3`, the normal of the mesh in the world, turned toward the camera in the fragment stage. | Vertex, fragment, field |
| `vertexColor` | `vec4`, the color of the vertices. | Vertex, fragment, field |
| `time` | `float`, the time of the world in seconds. | Vertex, fragment, field |
| `viewDirection` | `vec3`, the direction from the point to the camera. | Fragment, field |
| `viewDepth` | `float`, the distance of the point along the camera in meters. | Fragment, field |
| `skyDirection` | `vec3`, the direction from the camera through the pixel, which a sky reads. | Fragment, field |
| `postColor` | `vec4`, the color of the image of the pass at the pixel. | Post |

Math, whose inputs are generic unless the table gives their size, and which runs in every place:

| Type | Inputs | Value |
| --- | --- | --- |
| `add`, `subtract`, `multiply`, `divide`, `minimum`, `maximum`, `modulo` | `a`, `b` | The operation on each component. |
| `power` | `base`, `exponent` | `base` to the power of `exponent`. |
| `step` | `edge`, `x` | 0 where `x` is below `edge` and 1 elsewhere. |
| `abs`, `floor`, `ceil`, `fract`, `sin`, `cos`, `sqrt`, `exp`, `negate`, `oneMinus`, `saturate` | `x` | The function of each component, `oneMinus` giving `1 - x` and `saturate` clamping to 0 and 1. |
| `mix` | `a`, `b`, `t` | `a` blended toward `b` by `t`. |
| `clamp` | `x`, `minimum` (0), `maximum` (1) | `x` within the two limits. |
| `smoothstep` | `edge0`, `edge1`, `x` | The smooth step from 0 to 1 between the edges. |
| `dot`, `distance` | `a`, `b` | A `float`. |
| `length` | `x` | A `float`. |
| `normalize` | `x` | The vector with a length of 1. |
| `cross` | `a` and `b`, `vec3` | A `vec3`. |
| `vec2`, `vec3`, `vec4` | `x`, `y`, `z`, `w`, `float` (0) | A vector of the numbers. |

Textures, which read the `texture` parameter that the node names. In the vertex stage and in a field, a texture reads the full size of its mipmap, since those places have no size of a pixel.

| Type | Inputs | Value | Places |
| --- | --- | --- | --- |
| `texture` | `uv`, `vec2` (the `uv`) | `vec4`, the texel. | All |
| `normalMap` | `uv`, `vec2` (the `uv`), `strength`, `float` (1) | `vec3`, the normal in the world of a normal texture of glTF, its slope scaled by `strength`. | Fragment |
| `triplanar` | `point`, `vec3` (the `worldPosition`), `normal`, `vec3` (the `normal`), `scale`, `float` (1), `sharpness`, `float` (4) | `vec4`, the texture projected along the three axes of the world, `scale` times over each meter, and the three blended by how much the normal faces each axis, the sharper the larger `sharpness`. | Vertex, fragment, field |
| `parallax` | `uv`, `vec2` (the `uv`), `depth`, `float` (0.05) | `vec2`, the coordinates moved along the view over a height texture, whose red channel is 1 at the top and 0 at `depth` units of the texture below it. | Fragment |
| `matcap` | `normal`, `vec3` (the `normal`) | `vec4`, the texel of a matcap texture at the normal as the eye sees it. | Fragment |
| `equirectangular` | `direction`, `vec3` (the `skyDirection`) | `vec4`, the texel of an equirectangular image in a direction, with up at the top of the image and negative `z` in its middle. | Fragment, field |
| `stochasticTiling` | `uv`, `vec2` (the `uv`) | `vec4`, the texture tiled without a visible repeat, which reads it with a random offset in each cell of a grid of triangles and blends the three cells around the point. | Fragment, post |
| `blur` | `uv`, `vec2` (the `uv`), `radius`, `float` (1) | `vec4`, nine samples of the texture in the weights of a binomial filter, each `radius` texels apart. A `blur` without a `texture` in a post material blurs the image of the pass. | All |

Patterns and noise:

| Type | Inputs | Value | Places |
| --- | --- | --- | --- |
| `noise` | `point`, `vec3` (the `worldPosition`) | `float`, value noise from 0 to 1 that changes smoothly over one unit. | All |
| `voronoi` | `point`, `vec3` (the `worldPosition`) | `vec3`, the cells of one random point in each cube of one unit: `x` the distance to the nearest point, `y` the distance between the nearest two, which is 0 on the edges between cells, and `z` a random number from 0 to 1 of the nearest cell. | All |
| `curlNoise` | `point`, `vec3` (the `worldPosition`) | `vec3`, a flow without sources or sinks that swirls smoothly over one unit, such as the flow of smoke. | All |
| `checker` | `uv`, `vec2` (the `uv`), `scale`, `float` (1) | `float`, 0 and 1 in squares of one unit of `uv` times `scale`. | All |
| `rotateUv` | `uv`, `vec2` (the `uv`), `angle`, `float` (0), `center`, `vec2` (0.5) | `vec2`, the coordinates turned by `angle` radians around `center`. | All |
| `spriteFrame` | `uv`, `vec2` (the `uv`), `columns`, `float` (1), `rows`, `float` (1), `frame`, `float` (0) | `vec2`, the coordinates of a frame of a sheet of `columns` by `rows` frames, counted from the top left along each row, which start again past the last frame. | All |
| `oscillator` | `frequency`, `float` (1), `amplitude`, `float` (1), `phase`, `float` (0) | `float`, a sine wave of the time with `frequency` waves per second. | Vertex, fragment, field |
| `heightBlend` | `a`, `b`, generic, `heightA` and `heightB`, `float`, `t`, `float` (0.5), `contrast`, `float` (0.1) | `a` blended toward `b` by `t`, where the higher of the two layers shows through within `contrast` of the height of the other, such as sand between stones. | All |

The view and the scene:

| Type | Inputs | Value | Places |
| --- | --- | --- | --- |
| `fresnel` | `power`, `float` (5) | `float`, from 0 where the surface faces the camera to 1 at its silhouette. | Fragment, field |
| `depthFade` | `distance`, `float` (1) | `float`, the share from 0 to 1 by which a blended surface fades over `distance` meters in front of the opaque surface behind it, such as the edge of water or a particle that touches the ground. It is 1 in the variants without `soft`, which read no surface behind them. | Fragment |
| `sceneDepth` | `uv`, `vec2` (the `uv`) | `float`, the distance in meters along the camera of the opaque surface behind the point, or -1 where only the sky lies behind it or in a variant without `soft`. A post material reads it at `uv`. | Fragment, post |
| `sceneColor` | `uv`, `vec2` (the `uv`) | `vec4`, the color of the image of the pass. A surface that shows the scene behind it uses `transmission` instead. | Post |
| `sceneNormal` | `uv`, `vec2` (the `uv`) | `vec3`, the normal in the world of the opaque surface at `uv`. | Post |
| `rayMarch` | `distance`, a field, `maxDistance`, `float` (100), and the key `steps`, a whole number from 1 to 256 (64) | Two outputs, `position` and `normal`, both `vec3`: the point where the ray of the pixel from the point of the mesh reaches the shape whose signed distance in meters the field `distance` gives, and the normal of the shape there. A pixel whose ray leaves the shape behind after `maxDistance` meters or `steps` steps draws nothing. | Fragment |

The input `distance` of `rayMarch` is a field: the compiler writes the nodes that it reaches as a function of the point, which the march calls at every step, so the field reads the `worldPosition` of each point it visits. A surface that writes the `position` of a march moves the depth of the pixel to that point, so the shape meets the rest of the scene where it really is, such as a sphere of a few triangles that marches a rounded shape inside it.

```json
{
  "nodes": {
    "here": {"type": "worldPosition"},
    "ball": {"type": "length", "inputs": {"x": {"node": "here"}}},
    "shape": {"type": "subtract", "inputs": {"a": {"node": "ball"}, "b": 0.4}},
    "march": {"type": "rayMarch", "steps": 48, "inputs": {"distance": {"node": "shape"}, "maxDistance": 2}},
    "out": {"type": "surface", "inputs": {"position": {"node": "march", "output": "position"}, "normal": {"node": "march", "output": "normal"}, "baseColor": [0.2, 0.6, 0.9]}}
  }
}
```

## Functions

A function is code of the Haylen shader language that nodes call like a kind of their own, for what no node does. The key `functions` maps the name of each function to its `inputs`, which map the name of each input to its type in order, its `returns`, the type of its value, and its `code`, the body of the function as one text or a list of lines. A node calls it by its name, with an input for each input of the function.

```json
{
  "functions": {
    "rounded": {"inputs": {"point": "vec3", "size": "vec3"}, "returns": "float", "code": [
      "vec3 q = abs(point) - size;",
      "return length(max(q, 0.0)) + min(max(q.x, max(q.y, q.z)), 0.0) - 0.05;"
    ]}
  },
  "nodes": {
    "here": {"type": "worldPosition"},
    "box": {"type": "rounded", "inputs": {"point": {"node": "here"}, "size": [0.3, 0.3, 0.3]}},
    "march": {"type": "rayMarch", "inputs": {"distance": {"node": "box"}}},
    "out": {"type": "surface", "inputs": {"position": {"node": "march", "output": "position"}, "normal": {"node": "march", "output": "normal"}}}
  }
}
```

The types are `float`, `vec2`, `vec3` and `vec4`. A function runs in every place, and a mistake in its code names the line of the graph that holds it. The name of a function, and of its inputs, follows the rules of a parameter and is not the name of a kind of node or of an output.

## Subgraphs

A subgraph is a group of nodes that a graph uses as one node, such as a shape that several materials share. The key `subgraphs` maps the name of each subgraph to its `inputs` and its `outputs`, which map names to types, and to its `nodes`. A node of the type `input` with the `name` of an input gives the value of that input, and the one node of the type `return` takes an input for each output. A node calls the subgraph by its name, with an input for each input of the subgraph, and a link to a subgraph with several outputs names the `output` it reads.

```json
{
  "subgraphs": {
    "double": {"inputs": {"x": "float"}, "outputs": {"y": "float"}, "nodes": {
      "in": {"type": "input", "name": "x"},
      "twice": {"type": "multiply", "inputs": {"a": {"node": "in"}, "b": 2}},
      "back": {"type": "return", "inputs": {"y": {"node": "twice"}}}
    }}
  },
  "nodes": {
    "uv": {"type": "uv"},
    "a": {"type": "double", "inputs": {"x": {"node": "uv", "channels": "x"}}},
    "out": {"type": "surface", "inputs": {"roughness": {"node": "a"}}}
  }
}
```

The compiler writes the nodes of each call in place, with the inputs of that call, so a subgraph costs what its nodes cost. A subgraph calls functions and other subgraphs, and a subgraph that calls itself, directly or through others, is an error.

## The outputs

The graph has one output, a node whose type is one of the outputs below. Its inputs fill the fields of its contract, and an input that the graph leaves out keeps the value that the contract starts with. The output decides the library that the shader includes and the variants it compiles, so the renderer draws the package as any shader of that contract.

The `surface` output is the surface of a mesh lit by the standard model of the surface contract:

| Input | Size | Meaning |
| --- | --- | --- |
| `vertexOffset` | `vec3` | How far each vertex moves in the world in meters, in the vertex stage. |
| `baseColor` | `vec3` | The base color in linear light. |
| `alpha` | `float` | The alpha. |
| `metallic` | `float` | The metallic share. |
| `roughness` | `float` | The roughness. |
| `normal` | `vec3` | The normal in the world. |
| `occlusion` | `float` | The share of the light from every side that reaches the point. |
| `emission` | `vec3` | The light that the surface gives off in linear light. |
| `transmission` | `float` | The share of the light that passes through the surface, which shows the scene behind it bent by `ior`. |
| `ior` | `float` | The index of refraction. |
| `additive` | `float` | The share of the color that adds to the scene behind it instead of covering it. |
| `position` | `vec3` | The point in the world that the pixel shows, such as the `position` of a `rayMarch`, which moves the depth of the pixel there. |

The other outputs:

| Type | Inputs | What it is |
| --- | --- | --- |
| `unlit` | `vertexOffset`, `color`, `vec3`, `alpha`, `additive` | A surface that no light reaches, which shows its `color` as it is. |
| `toon` | `vertexOffset`, `baseColor`, `alpha`, `roughness`, `normal`, `occlusion`, `emission`, `bands`, `float` (3), `softness`, `float` (0.05) | A surface lit in `bands` flat steps of light, with edges `softness` wide, and a highlight of one flat spot. |
| `hair` | `vertexOffset`, `baseColor`, `alpha`, `roughness`, `normal`, `occlusion`, `emission`, `direction`, `vec3` (the tangent of the mesh), `shift`, `float` (0.1) | Strands along `direction` with two highlights across them, a white one moved along the strands by `shift` and one in the color of the hair moved the other way. |
| `particle` | `vertexOffset`, `baseColor`, `alpha`, `emission`, `additive` | A particle of 3D, whose quad turns toward the camera as the particles of the engine do. |
| `sky` | `color`, `vec3` | The sky around the camera, drawn on a dome that moves with the camera, whose `skyDirection` is the direction of each pixel. |
| `fog` | `color`, `vec3`, `density`, a field, and the key `steps`, a whole number from 1 to 256 (32) | A volume of fog inside a box of one unit around the origin of the mesh, which marches `steps` points through the box and the field `density`, the share of the light that one meter of fog takes at each point, and stops at the opaque surface behind it. |
| `post` | `color`, `vec4` (the `postColor`) | A post material, which draws the image of the pass again with the `color` of each pixel. |

The variants of a `surface`, an `unlit`, a `toon` and a `hair` output derive from the variants that the surface library, `haylen/3d/surface3d.glsl`, declares for every program with `@variants *`. A `surface` keeps them as they are, or writes its depth in each of them when it moves its `position`. An `unlit` output takes those that light nothing. A `toon` and a `hair` output add the `extensions` feature to each lit one, since those variants hold the shading models besides the standard one, so a material of either draws with the `extensions` feature of 3D. A `particle`, a `sky` and a `fog` compile on the variants of their library, `haylen/particles3d.glsl`, `haylen/skydome3d.glsl` and `haylen/fog3d.glsl` of the shader library of the engine, which also describes the settings of the material that each one needs, such as a fog that blends, faces both ways and reads the surface behind it. A `post` writes the program `graph_post`, whose vertex stage is the one of `haylen/post3d.glsl`.

```json
{
  "parameters": {"thickness": {"type": "float"}},
  "nodes": {
    "wisps": {"type": "noise"},
    "dense": {"type": "multiply", "inputs": {"a": {"node": "wisps"}, "b": {"parameter": "thickness"}}},
    "out": {"type": "fog", "steps": 24, "inputs": {"color": [0.7, 0.75, 0.8], "density": {"node": "dense"}}}
  }
}
```

## How a graph compiles

The compiler reads every node, checks its type, its keys and its inputs, and then writes each place from the output back. It writes a node only when a field of the output reaches it, so nodes that reach no output leave no code. It folds a node whose inputs are all constants into its value, computed in the floats of 32 bits that the GPU runs, writes each distinct expression once however many nodes compute it, and names its values `g0`, `g1` and on in the order the output reaches them, so the order of the nodes in the file and their ids never change the source. The same graph therefore always gives the same package. Each line of the shader that it writes keeps the line of the graph that it comes from, so a mistake that the compiler finds in the shader, such as one in the code of a function, names the line of the graph.

## Errors

Every mistake names the file, the line and the column of the node or the value it is about, and the id of its node, such as:

```text
rim.materialgraph:2:8: error: The nodes "a" and "b" form a cycle, so none of them has a value. Remove one of their links.
rim.materialgraph:3:53: error: The input "emission" of the node "out" takes a vec3, while its value is a vec2.
rim.materialgraph:2:10: error: The node "rim" of the type "fresnel" cannot run in the vertex stage, where the "vertexOffset" of the output runs.
rim.materialgraph:5:53: error: The link to the node "march" needs the "output" it reads, one of the outputs of the node.
```

A mistake of the JSON itself, such as a missing comma, names its place the same way.
