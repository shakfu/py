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
            780.0,
            380.0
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
                    "text": "@fn: numbers to a Python function (examples/tests/note_functions.py)",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-2",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        40.0,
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
                    "id": "obj-3",
                    "maxclass": "message",
                    "patching_rect": [
                        100.0,
                        40.0,
                        194.0,
                        22.0
                    ],
                    "text": "execfile note_functions.py",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-4",
                    "maxclass": "comment",
                    "patching_rect": [
                        300.0,
                        41.0,
                        262.0,
                        20.0
                    ],
                    "text": "each object loads the script at open",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-5",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        80.0,
                        240.0,
                        20.0
                    ],
                    "text": "snap: nearest note of the scale",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-6",
                    "maxclass": "number",
                    "patching_rect": [
                        20.0,
                        110.0,
                        60.0,
                        22.0
                    ],
                    "outlettype": [
                        "",
                        "bang"
                    ],
                    "parameter_enable": 0,
                    "numinlets": 1,
                    "numoutlets": 2,
                    "minimum": 0,
                    "maximum": 127
                }
            },
            {
                "box": {
                    "id": "obj-7",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        180.0,
                        180.0,
                        22.0
                    ],
                    "text": "py @name fn_snap @fn snap",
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
                    "id": "obj-8",
                    "maxclass": "number",
                    "patching_rect": [
                        20.0,
                        215.0,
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
                    "id": "obj-9",
                    "maxclass": "comment",
                    "patching_rect": [
                        86.0,
                        111.0,
                        60.0,
                        20.0
                    ],
                    "text": "note in",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-10",
                    "maxclass": "comment",
                    "patching_rect": [
                        86.0,
                        216.0,
                        60.0,
                        20.0
                    ],
                    "text": "snapped",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-11",
                    "maxclass": "message",
                    "patching_rect": [
                        150.0,
                        110.0,
                        194.0,
                        22.0
                    ],
                    "text": "\"SCALE = [0, 3, 5, 7, 10]\"",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-12",
                    "maxclass": "message",
                    "patching_rect": [
                        150.0,
                        140.0,
                        236.0,
                        22.0
                    ],
                    "text": "\"SCALE = [0, 2, 4, 5, 7, 9, 11]\"",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-13",
                    "maxclass": "comment",
                    "patching_rect": [
                        420.0,
                        80.0,
                        260.0,
                        20.0
                    ],
                    "text": "soften: two numbers in, a list out",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-14",
                    "maxclass": "newobj",
                    "patching_rect": [
                        420.0,
                        180.0,
                        200.0,
                        22.0
                    ],
                    "text": "py @name fn_soften @fn soften",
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
                    "id": "obj-15",
                    "maxclass": "message",
                    "patching_rect": [
                        420.0,
                        110.0,
                        47.0,
                        22.0
                    ],
                    "text": "60 32",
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
                        485.0,
                        110.0,
                        47.0,
                        22.0
                    ],
                    "text": "60 64",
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
                        550.0,
                        110.0,
                        54.0,
                        22.0
                    ],
                    "text": "60 100",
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
                    "maxclass": "newobj",
                    "patching_rect": [
                        420.0,
                        215.0,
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
                    "id": "obj-19",
                    "maxclass": "message",
                    "patching_rect": [
                        420.0,
                        245.0,
                        120.0,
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
                    "id": "obj-20",
                    "maxclass": "comment",
                    "patching_rect": [
                        546.0,
                        246.0,
                        150.0,
                        20.0
                    ],
                    "text": "note, softer velocity",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-21",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        255.0,
                        240.0,
                        20.0
                    ],
                    "text": "average: any count of numbers",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1,
                    "fontface": 1
                }
            },
            {
                "box": {
                    "id": "obj-22",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        315.0,
                        210.0,
                        22.0
                    ],
                    "text": "py @name fn_average @fn average",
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
                    "id": "obj-23",
                    "maxclass": "flonum",
                    "patching_rect": [
                        20.0,
                        345.0,
                        80.0,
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
                    "id": "obj-24",
                    "maxclass": "message",
                    "patching_rect": [
                        20.0,
                        285.0,
                        47.0,
                        22.0
                    ],
                    "text": "1 2 6",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-25",
                    "maxclass": "message",
                    "patching_rect": [
                        75.0,
                        285.0,
                        61.0,
                        22.0
                    ],
                    "text": "0.5 1.5",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-26",
                    "maxclass": "message",
                    "patching_rect": [
                        150.0,
                        285.0,
                        47.0,
                        22.0
                    ],
                    "text": "2 + 2",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-27",
                    "maxclass": "comment",
                    "patching_rect": [
                        203.0,
                        286.0,
                        178.0,
                        20.0
                    ],
                    "text": "has a symbol: still code",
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
                        420.0,
                        315.0,
                        112.0,
                        22.0
                    ],
                    "text": "print fn-error",
                    "outlettype": [],
                    "numinlets": 1,
                    "numoutlets": 0
                }
            },
            {
                "box": {
                    "id": "obj-29",
                    "maxclass": "message",
                    "patching_rect": [
                        420.0,
                        285.0,
                        82.0,
                        22.0
                    ],
                    "text": "fn missing",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-30",
                    "maxclass": "comment",
                    "patching_rect": [
                        508.0,
                        286.0,
                        192.0,
                        20.0
                    ],
                    "text": "then click 60 64: an error",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-31",
                    "maxclass": "message",
                    "patching_rect": [
                        420.0,
                        340.0,
                        75.0,
                        22.0
                    ],
                    "text": "fn soften",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-32",
                    "maxclass": "comment",
                    "patching_rect": [
                        501.0,
                        341.0,
                        87.0,
                        20.0
                    ],
                    "text": "restores it",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            }
        ],
        "lines": [
            {
                "patchline": {
                    "source": [
                        "obj-2",
                        0
                    ],
                    "destination": [
                        "obj-3",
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
                        "obj-7",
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
                        "obj-8",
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
                        "obj-7",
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
                        "obj-7",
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
                        "obj-7",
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
                        "obj-14",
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
                        "obj-14",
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
                        "obj-18",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-18",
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
                        "obj-3",
                        0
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
                        "obj-3",
                        0
                    ],
                    "destination": [
                        "obj-22",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-22",
                        0
                    ],
                    "destination": [
                        "obj-23",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-24",
                        0
                    ],
                    "destination": [
                        "obj-22",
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
                        "obj-22",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-26",
                        0
                    ],
                    "destination": [
                        "obj-22",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-7",
                        1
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
                        "obj-14",
                        1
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
                        "obj-22",
                        1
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
                        "obj-29",
                        0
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
                        "obj-31",
                        0
                    ],
                    "destination": [
                        "obj-14",
                        0
                    ]
                }
            }
        ]
    }
}