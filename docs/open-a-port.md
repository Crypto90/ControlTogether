# Open a port for friends

With most routers you never need this: friends get in by themselves. It helps when the app says
that a friend found your room but your two routers could not connect.

You tell your router once: what arrives on these two ports goes to the computer you host on.

| Port | Protocol | For |
| :--- | :--- | :--- |
| 9410 | UDP | friends with the app |
| 9411 | UDP | friends in a web browser |

The numbers are the ones under **Settings → Network & invites** in the app, if you changed them.

1. **First, the easy way.** Many routers open ports by themselves when a program asks. In your
   router's settings look for **UPnP** and switch it on. Then start hosting again: the stream menu says
   whether your router opened the ports.
2. **By hand.** Open your router's page in a browser. Its address is often `192.168.1.1`,
   `192.168.0.1` or `192.168.178.1`; the sticker on the router has it, with the password. Look for
   **Port forwarding**, sometimes called **NAT**, **Virtual server** or **Permit access**.
3. Add a rule for each port: protocol **UDP**, the same number outside and inside, and as the device
   the computer you host on.
4. Host again and let your friend open the link once more.

**When it cannot help.** Some internet connections share one address between many customers (the app
says that your router has no internet address of its own). There a port in your router leads nowhere.
A [relay](relay.md) gets everybody in: the project's is for [supporters](supporters.md), and you can
also run one of your own.

**Is it safe?** Only somebody with your invite gets in: everything else that arrives on these ports is
ignored. Nothing listens there while you are not hosting.

More about how friends find you: [Joining without a forwarded port](nat-traversal.md).
