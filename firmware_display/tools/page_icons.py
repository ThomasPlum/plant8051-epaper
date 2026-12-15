"""Panel pictograms, authored on an 18-unit grid. Render each size natively."""
from PIL import Image, ImageDraw

NAMES = """Plant Drop Drops DropOff Thermometer Rain Sun Sunrise Sunset Alarm Clock
Chart Badge History Smile Check Warning Info Hourglass ShieldCheck ShieldLock User
UserPlus UserMinus List Calendar Adjust Pause Bulb Plug Chip Cross""".split()


def bitmap(name, size):
    scale = 4
    image = Image.new("L", (size * scale, size * scale))
    d = ImageDraw.Draw(image)
    unit = size * scale / 18
    stroke = round(1.65 * unit)

    def coords(points):
        return tuple(round(v * unit) for v in points)

    def line(*points):
        d.line(coords(points), fill=255, width=stroke, joint="curve")

    def oval(x, y, r, solid=False):
        d.ellipse(coords((x-r, y-r, x+r, y+r)), outline=255, width=stroke,
                  fill=255 if solid else None)

    def box(x, y, w, h):
        d.rectangle(coords((x, y, x+w, y+h)), outline=255, width=stroke)

    def drop(x, y, k):
        points = [(0,-6),(-3,-2),(-4,1),(-4,3),(-2,5),(1,5),(3,4),(4,2),(4,0),(0,-6)]
        line(*(v for a,b in points for v in (x+a*k,y+b*k)))

    if name == "Plant":
        line(9,16,9,10,5,7)
        line(8,11,4,11,2,8,1,4,6,5,9,8,9,11)
        line(9,12,10,6,13,3,17,2,16,7,13,10,9,11)
        line(4,16,14,16)
    elif name in ("Drop", "DropOff", "Drops"):
        if name == "Drops":
            drop(6,10,1); drop(13,6,.72)
        else:
            drop(9,9,1.28)
            if name == "DropOff":
                line(1,2,16,17)
    elif name == "Thermometer":
        oval(8,13,3); line(6,10,6,4,7,2,9,2,10,4,10,11)
        line(8,6,8,13); line(12,5,15,5); line(12,8,14,8)
    elif name == "Rain":
        line(3,10,2,8,3,6,5,6,7,3,10,3,12,6,14,6,16,8,15,10,3,10)
        for x in (5,9,13):
            line(x,12,x-2,16)
    elif name in ("Sun", "Sunrise", "Sunset"):
        if name == "Sun":
            oval(9,9,3.5)
            for ends in [(9,1,9,4),(9,14,9,17),(1,9,4,9),(14,9,17,9),
                         (3,3,5,5),(13,13,15,15),(3,15,5,13),(13,5,15,3)]:
                line(*ends)
        else:
            line(1,13,17,13); line(3,16,15,16); line(4,12,5,9,8,8,11,8,14,12)
            line(9,1,9,6)
            if name == "Sunrise": line(6,4,9,1,12,4)
            else: line(6,3,9,6,12,3)
    elif name in ("Clock", "Alarm", "History"):
        oval(9,9.5,6); line(9,5,9,10,12,11)
        if name == "Alarm":
            line(2,5,5,2); line(13,2,16,5); line(5,14,3,17); line(13,14,15,17)
        if name == "History":
            line(1,4,2,9,6,7)
    elif name == "Chart":
        line(2,2,2,16,17,16); line(6,13,6,9); line(10,13,10,4); line(14,13,14,7)
    elif name == "Badge":
        box(1,4,16,11); line(7,2,11,2); oval(6,8,1.5,True)
        line(3,13,4,11,7,11,8,13); line(10,8,15,8); line(10,11,14,11)
    elif name in ("Smile","Check","Info"):
        oval(9,9,7.4)
        if name == "Smile":
            oval(6,7,1,True); oval(12,7,1,True); line(5,10,7,12,10,13,13,10)
        elif name == "Check": line(4.5,9,8,12,13.5,6)
        else: oval(9,5,1,True); line(9,8,9,13)
    elif name == "Warning":
        line(1,15,9,2,17,15,1,15); line(9,7,9,10); oval(9,12.5,.85,True)
    elif name == "Hourglass":
        line(3,2,15,2); line(3,16,15,16)
        line(5,3,5,5,12,12,13,15); line(13,3,13,5,6,12,5,15)
    elif name.startswith("Shield"):
        line(9,1,16,4,15,10,13,13,9,16,5,13,3,10,2,4,9,1)
        if name == "ShieldCheck": line(5,8,8,11,13,6)
        else: box(6.5,8,5,4); line(7.5,8,7.5,6,9,5,10.5,6,10.5,8)
    elif name.startswith("User"):
        x = 8 if name == "User" else 6
        oval(x,5,3); line(x-5,16,x-5,13,x-3,10,x+2,10,x+5,13,x+5,16)
        if name != "User":
            line(11,7,17,7)
            if name == "UserPlus": line(14,4,14,10)
    elif name == "List":
        for y in (4,9,14):
            oval(3,y,.9,True); line(6,y,16,y)
    elif name == "Calendar":
        line(9,15,2,15,2,4,15,4,15,8); line(2,7,14,7); line(5,1,5,5); line(11,1,11,5)
        oval(12.5,12.5,4); line(12,10,12,13,15,14)
    elif name == "Adjust":
        for y,x in ((4,6),(9,12),(14,8)):
            line(2,y,x-2,y); oval(x,y,2); line(x+2,y,16,y)
    elif name == "Pause":
        box(4,3,3,12); box(11,3,3,12)
    elif name == "Bulb":
        line(6,13,6,11,3,7,4,4,6,2,11,2,14,4,15,7,12,11,12,13,6,13)
        line(7,16,11,16)
    elif name == "Plug":
        line(2,16,6,12,4,10,8,6,13,11,9,15,6,12)
        line(8,7,11,4); line(12,10,14,8); line(13,1,17,5); line(17,1,13,5)
    elif name == "Chip":
        box(4,4,10,10); box(7,7,4,4)
        for p in (6,9,12):
            line(p,1,p,4); line(p,14,p,17); line(1,p,4,p); line(14,p,17,p)
    elif name == "Cross":
        line(3,3,15,15); line(15,3,3,15)
    else:
        raise ValueError(name)
    return image.resize((size,size),Image.Resampling.BOX).point(lambda x: 255 if x>=110 else 0, "1")

