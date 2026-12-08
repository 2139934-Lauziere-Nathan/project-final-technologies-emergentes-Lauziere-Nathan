import asyncio
import vgamepad as vg
from bleak import BleakClient, BleakScanner

#variable d'identification du serveur bluetooth, doivent etre les meme que dans le script arduino
SERVICE_UUID = "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
CHARACTERISTIC_UUID = "6e400003-b5a3-f393-e0a9-e50e24dcca9e"
DEVICE_NAME = "ESP32_Dual_Stick"  

#initialisation du gamepad virtuel (controlleur xbox 360)
gamepad = vg.VX360Gamepad()

#liste des boutton xbox, l'ordre dicte quel boutton du packet fait quoi
mappingBoutton = [
    #module droit
    vg.XUSB_BUTTON.XUSB_GAMEPAD_START,
    vg.XUSB_BUTTON.XUSB_GAMEPAD_B,
    vg.XUSB_BUTTON.XUSB_GAMEPAD_X,
    vg.XUSB_BUTTON.XUSB_GAMEPAD_Y,
    vg.XUSB_BUTTON.XUSB_GAMEPAD_A,
    #module gauche
    vg.XUSB_BUTTON.XUSB_GAMEPAD_BACK,
    vg.XUSB_BUTTON.XUSB_GAMEPAD_DPAD_LEFT,
    vg.XUSB_BUTTON.XUSB_GAMEPAD_DPAD_RIGHT,
    vg.XUSB_BUTTON.XUSB_GAMEPAD_DPAD_DOWN,
    vg.XUSB_BUTTON.XUSB_GAMEPAD_DPAD_UP
]

print('depart du script')

def handle_controller_data(characteristic, packet):
    """
    desc : deconstruit un packet recus et applique ses valeurs au controlleur virtuel
    param 
    characteristic : la characteristic qui a envoyer le packet, utiliser pour le callback
    (bytearray) packet : le packet envoyer par la manete
    """
    #verifie que un controlleur a ete cree avant de tenter d'y appliquer des valeur
    if gamepad is None:
        return

    #verifie le nombre de byte dans le packet, 4 int de 4 byte + 10 boutton + 2 byte de remplissage
    if len(packet) < 28:
        return
    #deconstruit le packet, un int tout les 4 byte
    axe1y = int.from_bytes(packet[0:4], "little", signed=True)
    axe1x = int.from_bytes(packet[4:8], "little", signed=True)

    axe2y = int.from_bytes(packet[8:12], "little", signed=True)
    axe2x = int.from_bytes(packet[12:16], "little", signed=True)
    #array de boutton 
    bouttons = []

  
    #applique les valeur au joystick de gauche
    gamepad.left_joystick(
    x_value=axe2x,
    y_value=axe2y
    )

    #applique les valeur au joystick de droite
    gamepad.right_joystick(
    x_value=axe1x,
    y_value=axe1y
    )
    
    #les bouttons sont apres les axe, un byte par boutton
    bouttons = packet[16:26]

    #pour chaque boutton, le presse ou le relache selon sa valeur
    for i in range(len(bouttons)):
        if bouttons[i]:
            gamepad.press_button(button=mappingBoutton[i])
        else:
            gamepad.release_button(button=mappingBoutton[i])

    # envoie les nouvelle valeur du controlleur a windows
    gamepad.update()


async def recherche_esp():
    """
    desc : scan les appareil bluetooth pendant 5 seconde pour trouver la manete
    inspire de la fonction discover(self) de https://getwavecake.com/blog/getting-started-with-bluetooth-and-python-part-2/

    retour : (str) l'addresse de la manete, ou None si elle n'est pas trouver
    """
    appareils = await BleakScanner.discover(5.0, return_adv=True)

    for addresse in appareils:
        adv = appareils[addresse][1]
        # retrouve l'esp par le nom du service
        if (adv.local_name == DEVICE_NAME):
            return addresse

    return None


async def connection():
    """
    desc : trouve la manete et se connecte a elle
    inspire de la fonction connect(self) de https://getwavecake.com/blog/getting-started-with-bluetooth-and-python-part-2/

    retour : (BleakClient) le client connecter

    """
    #lance une recherche pour l'esp
    addresse = await recherche_esp()

    if addresse is None:
        raise Exception("esp introuvable")

    print("esp trouver, tentative de connection...")
    #lance une connextion par bleak
    client = BleakClient(addresse)
    await client.connect()
    print("Connecter")
    return client


async def main():
    """
    desc : la boucle principale, se connecte a la manete et recommence si la connect est perdu
    """
    while True:
        client = None
        try:
            client = await connection()
            # commence a recevoir les packet
            await client.start_notify(CHARACTERISTIC_UUID, handle_controller_data)

            # attend tant que la manete est connecter
            while client.is_connected:
                await asyncio.sleep(1)

        except Exception as erreur:
            print("connection impossible:", erreur)

        finally:
            if client is not None:
                await client.disconnect()
            # remet le controlleur virtuel a zero
            gamepad.reset()
            gamepad.update()

        # attend un peu avant de recommencer
        await asyncio.sleep(1)


# point de depart du script, ctrl+c pour l'arreter
if __name__ == "__main__":

    try:
        asyncio.run(main())

    except KeyboardInterrupt:
        print("Arret controller")