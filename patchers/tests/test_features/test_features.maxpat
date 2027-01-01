{
    "patcher": {
        "fileversion": 1,
        "appversion": {
            "major": 8,
            "minor": 5,
            "revision": 3,
            "architecture": "x64",
            "modernui": 1
        },
        "classnamespace": "box",
        "rect": [
            100.0,
            100.0,
            800.0,
            430.0
        ],
        "default_fontsize": 12.0,
        "default_fontface": 0,
        "default_fontname": "Arial",
        "gridsize": [
            15.0,
            15.0
        ],
        "boxes": [
            {
                "box": {
                    "id": "obj-1",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        10.0,
                        600.0,
                        20.0
                    ],
                    "text": "One-click check of the new py features (examples/tests/test_features.py)",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-2",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        32.0,
                        700.0,
                        52.0
                    ],
                    "text": "Click run. After about 2 seconds the box below shows \"11 passed, 0 failed\".\nFailures are red in the Max console. Messages about CodeTimeout are expected: one test needs them.\nTry it with Overdrive off and on.",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 3
                }
            },
            {
                "box": {
                    "id": "obj-3",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        95.0,
                        70.0,
                        22.0
                    ],
                    "text": "loadbang",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 1,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-4",
                    "maxclass": "message",
                    "patching_rect": [
                        100.0,
                        95.0,
                        229.0,
                        22.0
                    ],
                    "text": "execfile test_features_parts.py",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-5",
                    "maxclass": "comment",
                    "patching_rect": [
                        335.0,
                        96.0,
                        108.0,
                        20.0
                    ],
                    "text": "loaded at open",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-6",
                    "maxclass": "message",
                    "patching_rect": [
                        100.0,
                        125.0,
                        187.0,
                        22.0
                    ],
                    "text": "execfile test_features.py",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-7",
                    "maxclass": "comment",
                    "patching_rect": [
                        293.0,
                        126.0,
                        290.0,
                        20.0
                    ],
                    "text": "loaded at open; click both after editing",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-8",
                    "maxclass": "message",
                    "patching_rect": [
                        20.0,
                        160.0,
                        82.0,
                        22.0
                    ],
                    "text": "exec run()",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-9",
                    "maxclass": "comment",
                    "patching_rect": [
                        108.0,
                        161.0,
                        31.0,
                        20.0
                    ],
                    "text": "run",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-10",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        200.0,
                        130.0,
                        22.0
                    ],
                    "text": "py @name feat_tx",
                    "outlettype": [
                        "",
                        "bang",
                        "bang"
                    ],
                    "numinlets": 1,
                    "numoutlets": 3
                }
            },
            {
                "box": {
                    "id": "obj-11",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        245.0,
                        420.0,
                        22.0
                    ],
                    "text": "route fn limit preset rx result",
                    "outlettype": [
                        "",
                        "",
                        "",
                        "",
                        "",
                        ""
                    ],
                    "numinlets": 1,
                    "numoutlets": 6
                }
            },
            {
                "box": {
                    "id": "obj-12",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        300.0,
                        175.0,
                        22.0
                    ],
                    "text": "py @name feat_fn @fn total",
                    "outlettype": [
                        "",
                        "bang",
                        "bang"
                    ],
                    "numinlets": 1,
                    "numoutlets": 3
                }
            },
            {
                "box": {
                    "id": "obj-13",
                    "maxclass": "newobj",
                    "patching_rect": [
                        205.0,
                        300.0,
                        285.0,
                        22.0
                    ],
                    "text": "py @name feat_limit @max_execution_time 200",
                    "outlettype": [
                        "",
                        "bang",
                        "bang"
                    ],
                    "numinlets": 1,
                    "numoutlets": 3
                }
            },
            {
                "box": {
                    "id": "obj-14",
                    "maxclass": "preset",
                    "patching_rect": [
                        500.0,
                        300.0,
                        60.0,
                        22.0
                    ],
                    "outlettype": [
                        "preset",
                        "int",
                        "preset",
                        "int",
                        ""
                    ],
                    "numinlets": 1,
                    "numoutlets": 5
                }
            },
            {
                "box": {
                    "id": "obj-15",
                    "maxclass": "newobj",
                    "patching_rect": [
                        500.0,
                        340.0,
                        245.0,
                        22.0
                    ],
                    "text": "py @name feat_state @onpreset save()",
                    "outlettype": [
                        "",
                        "bang",
                        "bang"
                    ],
                    "numinlets": 1,
                    "numoutlets": 3
                }
            },
            {
                "box": {
                    "id": "obj-16",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        385.0,
                        165.0,
                        22.0
                    ],
                    "text": "py @name feat_rx @fn got",
                    "outlettype": [
                        "",
                        "bang",
                        "bang"
                    ],
                    "numinlets": 1,
                    "numoutlets": 3
                }
            },
            {
                "box": {
                    "id": "obj-17",
                    "maxclass": "newobj",
                    "patching_rect": [
                        570.0,
                        245.0,
                        80.0,
                        22.0
                    ],
                    "text": "prepend set",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 1,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-18",
                    "maxclass": "message",
                    "patching_rect": [
                        570.0,
                        275.0,
                        210.0,
                        22.0
                    ],
                    "text": "",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-19",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        125.0,
                        50.0,
                        22.0
                    ],
                    "text": "t b b",
                    "outlettype": [
                        "",
                        ""
                    ],
                    "numinlets": 1,
                    "numoutlets": 2
                }
            }
        ],
        "lines": [
            {
                "patchline": {
                    "source": [
                        "obj-8",
                        0
                    ],
                    "destination": [
                        "obj-10",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-6",
                        0
                    ],
                    "destination": [
                        "obj-10",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-10",
                        0
                    ],
                    "destination": [
                        "obj-11",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-11",
                        0
                    ],
                    "destination": [
                        "obj-12",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-11",
                        1
                    ],
                    "destination": [
                        "obj-13",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-11",
                        2
                    ],
                    "destination": [
                        "obj-14",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-14",
                        0
                    ],
                    "destination": [
                        "obj-15",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-11",
                        3
                    ],
                    "destination": [
                        "obj-16",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-11",
                        4
                    ],
                    "destination": [
                        "obj-17",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-17",
                        0
                    ],
                    "destination": [
                        "obj-18",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-12",
                        0
                    ],
                    "destination": [
                        "obj-16",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-4",
                        0
                    ],
                    "destination": [
                        "obj-12",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-4",
                        0
                    ],
                    "destination": [
                        "obj-13",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-4",
                        0
                    ],
                    "destination": [
                        "obj-15",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-4",
                        0
                    ],
                    "destination": [
                        "obj-16",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-3",
                        0
                    ],
                    "destination": [
                        "obj-19",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-19",
                        1
                    ],
                    "destination": [
                        "obj-4",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-19",
                        0
                    ],
                    "destination": [
                        "obj-6",
                        0
                    ]
                }
            }
        ]
    }
}