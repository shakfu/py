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
            760.0,
            470.0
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
                    "text": "clocking, sequencer and music: a step sequencer",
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
                        36.0
                    ],
                    "text": "Turn on Options > Overdrive. Notes go to the default MIDI output.\nWhile it plays, drag a slider or open menus: the rhythm holds. Then delete the py: the notes stop.",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 2
                }
            },
            {
                "box": {
                    "id": "obj-3",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        80.0,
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
                        80.0,
                        166.0,
                        22.0
                    ],
                    "text": "execfile test_metro.py",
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
                        272.0,
                        81.0,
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
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        340.0,
                        200.0,
                        22.0
                    ],
                    "text": "py @name metro_demo @fn tempo",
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
                    "id": "obj-7",
                    "maxclass": "message",
                    "patching_rect": [
                        20.0,
                        115.0,
                        138.0,
                        22.0
                    ],
                    "text": "exec metro.start()",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-8",
                    "maxclass": "comment",
                    "patching_rect": [
                        164.0,
                        116.0,
                        45.0,
                        20.0
                    ],
                    "text": "start",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-9",
                    "maxclass": "message",
                    "patching_rect": [
                        220.0,
                        115.0,
                        131.0,
                        22.0
                    ],
                    "text": "exec metro.stop()",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-10",
                    "maxclass": "comment",
                    "patching_rect": [
                        357.0,
                        116.0,
                        38.0,
                        20.0
                    ],
                    "text": "stop",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-11",
                    "maxclass": "number",
                    "patching_rect": [
                        20.0,
                        150.0,
                        60.0,
                        22.0
                    ],
                    "outlettype": [
                        "",
                        "bang"
                    ],
                    "parameter_enable": 0,
                    "numinlets": 1,
                    "numoutlets": 2
                }
            },
            {
                "box": {
                    "id": "obj-12",
                    "maxclass": "comment",
                    "patching_rect": [
                        86.0,
                        151.0,
                        300.0,
                        20.0
                    ],
                    "text": "tempo: @fn calls tempo() with it",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-13",
                    "maxclass": "message",
                    "patching_rect": [
                        20.0,
                        185.0,
                        236.0,
                        22.0
                    ],
                    "text": "exec \"pattern = arpeggio('Cm7')\"",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-14",
                    "maxclass": "message",
                    "patching_rect": [
                        260.0,
                        185.0,
                        257.0,
                        22.0
                    ],
                    "text": "exec \"pattern = arpeggio('Abmaj7')\"",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-15",
                    "maxclass": "message",
                    "patching_rect": [
                        20.0,
                        215.0,
                        215.0,
                        22.0
                    ],
                    "text": "exec \"pattern = euclid(5, 8)\"",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-16",
                    "maxclass": "message",
                    "patching_rect": [
                        260.0,
                        215.0,
                        292.0,
                        22.0
                    ],
                    "text": "exec \"pattern = euclid(7, 16, 'dorian')\"",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-17",
                    "maxclass": "message",
                    "patching_rect": [
                        20.0,
                        245.0,
                        187.0,
                        22.0
                    ],
                    "text": "exec \"metro.swing = 0.33\"",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-18",
                    "maxclass": "comment",
                    "patching_rect": [
                        213.0,
                        246.0,
                        45.0,
                        20.0
                    ],
                    "text": "swing",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-19",
                    "maxclass": "message",
                    "patching_rect": [
                        260.0,
                        245.0,
                        166.0,
                        22.0
                    ],
                    "text": "exec \"metro.swing = 0\"",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-20",
                    "maxclass": "comment",
                    "patching_rect": [
                        432.0,
                        246.0,
                        66.0,
                        20.0
                    ],
                    "text": "straight",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-21",
                    "maxclass": "message",
                    "patching_rect": [
                        20.0,
                        280.0,
                        110.0,
                        22.0
                    ],
                    "text": "exec follow(1)",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-22",
                    "maxclass": "comment",
                    "patching_rect": [
                        136.0,
                        281.0,
                        262.0,
                        20.0
                    ],
                    "text": "follow Max's transport, when started",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-23",
                    "maxclass": "message",
                    "patching_rect": [
                        20.0,
                        310.0,
                        110.0,
                        22.0
                    ],
                    "text": "exec follow(0)",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-24",
                    "maxclass": "comment",
                    "patching_rect": [
                        136.0,
                        311.0,
                        73.0,
                        20.0
                    ],
                    "text": "own tempo",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-25",
                    "maxclass": "toggle",
                    "patching_rect": [
                        440.0,
                        280.0,
                        24.0,
                        24.0
                    ],
                    "outlettype": [
                        "int"
                    ],
                    "parameter_enable": 0,
                    "numinlets": 1,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-26",
                    "maxclass": "newobj",
                    "patching_rect": [
                        440.0,
                        312.0,
                        90.0,
                        22.0
                    ],
                    "text": "transport",
                    "outlettype": [
                        "",
                        "",
                        "",
                        "",
                        "",
                        "",
                        "",
                        "",
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 9
                }
            },
            {
                "box": {
                    "id": "obj-27",
                    "maxclass": "comment",
                    "patching_rect": [
                        470.0,
                        282.0,
                        140.0,
                        20.0
                    ],
                    "text": "run the transport",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-28",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        385.0,
                        126.0,
                        22.0
                    ],
                    "text": "makenote 100 100",
                    "outlettype": [
                        "",
                        ""
                    ],
                    "numinlets": 3,
                    "numoutlets": 2
                }
            },
            {
                "box": {
                    "id": "obj-29",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        425.0,
                        63.0,
                        22.0
                    ],
                    "text": "noteout",
                    "outlettype": [],
                    "numinlets": 3,
                    "numoutlets": 0
                }
            },
            {
                "box": {
                    "id": "obj-30",
                    "maxclass": "newobj",
                    "patching_rect": [
                        160.0,
                        385.0,
                        133.0,
                        22.0
                    ],
                    "text": "print metro-notes",
                    "outlettype": [],
                    "numinlets": 1,
                    "numoutlets": 0
                }
            },
            {
                "box": {
                    "id": "obj-31",
                    "maxclass": "newobj",
                    "patching_rect": [
                        300.0,
                        385.0,
                        133.0,
                        22.0
                    ],
                    "text": "print metro-error",
                    "outlettype": [],
                    "numinlets": 1,
                    "numoutlets": 0
                }
            }
        ],
        "lines": [
            {
                "patchline": {
                    "source": [
                        "obj-3",
                        0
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
                        "obj-4",
                        0
                    ],
                    "destination": [
                        "obj-6",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-7",
                        0
                    ],
                    "destination": [
                        "obj-6",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-9",
                        0
                    ],
                    "destination": [
                        "obj-6",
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
                        "obj-6",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-13",
                        0
                    ],
                    "destination": [
                        "obj-6",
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
                        "obj-6",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-15",
                        0
                    ],
                    "destination": [
                        "obj-6",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-16",
                        0
                    ],
                    "destination": [
                        "obj-6",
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
                        "obj-6",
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
            },
            {
                "patchline": {
                    "source": [
                        "obj-21",
                        0
                    ],
                    "destination": [
                        "obj-6",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-23",
                        0
                    ],
                    "destination": [
                        "obj-6",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-25",
                        0
                    ],
                    "destination": [
                        "obj-26",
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
                        "obj-28",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-28",
                        0
                    ],
                    "destination": [
                        "obj-29",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-28",
                        1
                    ],
                    "destination": [
                        "obj-29",
                        1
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
                        "obj-30",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-6",
                        1
                    ],
                    "destination": [
                        "obj-31",
                        0
                    ]
                }
            }
        ]
    }
}