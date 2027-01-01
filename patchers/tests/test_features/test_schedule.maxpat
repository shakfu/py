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
            450.0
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
                    "text": "api.schedule against an api.Clock callback, with a busy main thread",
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
                        740.0,
                        52.0
                    ],
                    "text": "Turn on Options > Overdrive. Each run sends 41 bangs, 25 ms apart, and takes about a second. [cpuclock] times them.\nExpected: schedule stays near 0 ms when busy; clock is late by up to about 40 ms, because it runs Python on the main thread.\nWith Overdrive off, both are late when busy.",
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
                        100.0,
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
                        100.0,
                        187.0,
                        22.0
                    ],
                    "text": "execfile test_schedule.py",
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
                        293.0,
                        101.0,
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
                        270.0,
                        170.0,
                        22.0
                    ],
                    "text": "py @name sched @fn report",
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
                        135.0,
                        215.0,
                        22.0
                    ],
                    "text": "exec \"run('schedule', False)\"",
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
                        241.0,
                        136.0,
                        108.0,
                        20.0
                    ],
                    "text": "schedule, idle",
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
                        20.0,
                        165.0,
                        208.0,
                        22.0
                    ],
                    "text": "exec \"run('schedule', True)\"",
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
                        234.0,
                        166.0,
                        108.0,
                        20.0
                    ],
                    "text": "schedule, busy",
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
                        380.0,
                        135.0,
                        194.0,
                        22.0
                    ],
                    "text": "exec \"run('clock', False)\"",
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
                    "maxclass": "comment",
                    "patching_rect": [
                        580.0,
                        136.0,
                        87.0,
                        20.0
                    ],
                    "text": "clock, idle",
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
                        380.0,
                        165.0,
                        187.0,
                        22.0
                    ],
                    "text": "exec \"run('clock', True)\"",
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
                    "maxclass": "comment",
                    "patching_rect": [
                        573.0,
                        166.0,
                        87.0,
                        20.0
                    ],
                    "text": "clock, busy",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-15",
                    "maxclass": "message",
                    "patching_rect": [
                        20.0,
                        205.0,
                        89.0,
                        22.0
                    ],
                    "text": "exec stop()",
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
                    "maxclass": "comment",
                    "patching_rect": [
                        115.0,
                        206.0,
                        374.0,
                        20.0
                    ],
                    "text": "drops what is not sent yet; also try it during a run",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-17",
                    "maxclass": "comment",
                    "patching_rect": [
                        20.0,
                        235.0,
                        560.0,
                        20.0
                    ],
                    "text": "Also delete the py during a run, then undo: no crash, and no more bangs.",
                    "numinlets": 1,
                    "numoutlets": 0,
                    "linecount": 1
                }
            },
            {
                "box": {
                    "id": "obj-18",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        305.0,
                        230.0,
                        22.0
                    ],
                    "text": "route bang clear result",
                    "outlettype": [
                        "",
                        "",
                        "",
                        ""
                    ],
                    "numinlets": 1,
                    "numoutlets": 4
                }
            },
            {
                "box": {
                    "id": "obj-19",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        340.0,
                        70.0,
                        22.0
                    ],
                    "text": "cpuclock",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 1,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-20",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        375.0,
                        90.0,
                        22.0
                    ],
                    "text": "zl group 41",
                    "outlettype": [
                        "",
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 2
                }
            },
            {
                "box": {
                    "id": "obj-21",
                    "maxclass": "newobj",
                    "patching_rect": [
                        20.0,
                        410.0,
                        70.0,
                        22.0
                    ],
                    "text": "deferlow",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 1,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-22",
                    "maxclass": "message",
                    "patching_rect": [
                        110.0,
                        340.0,
                        61.0,
                        22.0
                    ],
                    "text": "zlclear",
                    "outlettype": [
                        ""
                    ],
                    "numinlets": 2,
                    "numoutlets": 1
                }
            },
            {
                "box": {
                    "id": "obj-23",
                    "maxclass": "newobj",
                    "patching_rect": [
                        260.0,
                        340.0,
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
                    "id": "obj-24",
                    "maxclass": "message",
                    "patching_rect": [
                        260.0,
                        375.0,
                        480.0,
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
                    "id": "obj-25",
                    "maxclass": "newobj",
                    "patching_rect": [
                        260.0,
                        270.0,
                        133.0,
                        22.0
                    ],
                    "text": "print sched-error",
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
                        "obj-6",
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
                        "obj-19",
                        0
                    ],
                    "destination": [
                        "obj-20",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-18",
                        1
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
                        "obj-20",
                        0
                    ]
                }
            },
            {
                "patchline": {
                    "source": [
                        "obj-20",
                        0
                    ],
                    "destination": [
                        "obj-21",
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
                        "obj-18",
                        2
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
                        "obj-23",
                        0
                    ],
                    "destination": [
                        "obj-24",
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
                        "obj-25",
                        0
                    ]
                }
            }
        ]
    }
}